#include "game/kanji_service.hpp"
#include "core/signal.hpp"
#include "game/kanji_relocations.hpp"
#include <3ds.h>
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <malloc.h>

extern "C" std::int32_t gohan_kanji_call(std::uint32_t entry, std::uint32_t stack_top, const std::uint32_t *arguments);
extern "C" void gohan_kanji_sync();

namespace gohan::game::kanji {
namespace {
constexpr std::uint32_t DictionaryCrc = 0x1A191078, SourceCrc = 0xB75F8ACB, CodeCrc = 0x423DC1C2;
constexpr Expected Known{SourceBytes, CodeBytes, CodeCrc, Relocations};
constexpr Machine Native{gohan_kanji_call, gohan_kanji_sync};
// 変換は重いので、ゲームのメインのスレッド（0x30）より低い優先度にして、ゲームのコマを止めない。
// 共通の作業のスレッドは優先度が高く、スタックも 4 KiB なので使わない。
constexpr int WorkerPriority = 0x31;
constexpr std::size_t WorkerStack = 0x8000; // ファイルの読み取り用。変換は領域の中のスタックで動く
constexpr unsigned ExitWaitMs = 1000;
constexpr u64 ShutdownJoinNs = 2000000000ull;

core::Signal stopping, running, finished;
// 以下は、仕事が無い間はゲームのスレッド、ある間は作業のスレッドだけが触る。
Thread worker = nullptr;
std::uint8_t *resident = nullptr;
char16_t reading[TextUnits];
std::size_t readingLength = 0; // 0 は用意だけ
Report last;
bool available = false; // 候補が読める

Arena View(std::uint8_t *bytes) { return {bytes, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(bytes))}; }
std::uint32_t Milliseconds(u64 from) {
    return static_cast<std::uint32_t>((svcGetSystemTick() - from) * 1000 / SYSCLOCK_ARM11);
}

// 本体の NAND にある 2 つの資源: 辞書（共有データ）と、キーボードのコード。
bool ReadSystemFile(bool code, std::uint8_t *out, std::uint32_t bytes, std::uint32_t crc) {
    const u32 title[4] = {code ? 0x0000C002u : 0x00011902u, code ? 0x00040030u : 0x0004009Bu, 0, 0};
    const u32 name[5] = {0, 0, code ? 2u : 0u, code ? 0x646F632Eu : 0u, code ? 0x65u : 0u}; // コードは ".code"
    const FS_Path archive{PATH_BINARY, sizeof(title), title}, path{PATH_BINARY, sizeof(name), name};
    Handle file = 0;
    if (R_FAILED(FSUSER_OpenFileDirectly(&file, ARCHIVE_SAVEDATA_AND_CONTENT, archive, path, FS_OPEN_READ, 0)) || !file)
        return false;
    u64 size = 0;
    u32 got = 0;
    // コードは、1 回で全体を読まないと失敗する。
    const bool read = R_SUCCEEDED(FSFILE_GetSize(file, &size)) && size == bytes &&
                      R_SUCCEEDED(FSFILE_Read(file, &got, 0, out, bytes)) && got == bytes;
    if (R_FAILED(FSFILE_Close(file))) svcCloseHandle(file);
    return read && Crc32({out, bytes}) == crc;
}

Failure Load() {
    auto *bytes = static_cast<std::uint8_t *>(memalign(0x1000, ArenaBytes));
    if (!bytes) return Failure::Allocate;
    Failure failure = Failure::None;
    if (!ReadSystemFile(false, bytes, DictionaryBytes, DictionaryCrc)) failure = Failure::Dictionary;
    else if (!ReadSystemFile(true, bytes + SourceOffset, SourceBytes, SourceCrc)) failure = Failure::Code;
    else failure = Prepare(View(bytes), Known, Native);
    if (failure != Failure::None) { std::free(bytes); return failure; }
    resident = bytes;
    return Failure::None;
}

void Work(void *) {
    if (!resident) {
        const auto from = svcGetSystemTick();
        last.failure = Load();
        last.prepare_ms = Milliseconds(from);
    }
    if (last.failure == Failure::None && readingLength) {
        const auto from = svcGetSystemTick();
        last.failure = Convert(View(resident), {reading, readingLength}, Native);
        last.convert_ms = Milliseconds(from);
        last.converted = last.failure == Failure::None;
        // スタックが溢れたら隣の文脈も壊れているかもしれない。次は用意からやり直す。
        if (last.failure == Failure::Stack) { std::free(resident); resident = nullptr; }
    }
    finished.Set();
}

bool Start(std::span<const char16_t> text) {
    if (worker || stopping.Get()) return false;
    std::copy(text.begin(), text.end(), reading);
    readingLength = text.size();
    last = {};
    available = false;
    finished.Set(false);
    running.Set();
    worker = threadCreate(Work, nullptr, WorkerStack, WorkerPriority, -2, false);
    if (!worker) running.Set(false);
    return worker != nullptr;
}
// 戻り値が正の「時間切れ」もあるので、ちょうど 0 の時だけ終わったとみなす。
bool Join(u64 limit) {
    if (!worker) return true;
    if (threadJoin(worker, limit) != 0) return false;
    threadFree(worker);
    worker = nullptr;
    running.Set(false);
    return true;
}
} // namespace

bool Preload() { return !resident && Start({}); }
bool Request(std::span<const char16_t> text) { return !text.empty() && text.size() < TextUnits && Start(text); }
bool Poll(Report &report) {
    if (!worker || !finished.Get() || !Join(0)) return false;
    available = last.converted;
    report = last;
    return true;
}
bool Busy() { return worker != nullptr; }
bool Resident() { return !worker && resident; }
const Output *Candidates() { return !worker && resident && available ? &Results(View(resident)) : nullptr; }
bool Release() {
    if (worker && (!finished.Get() || !Join(0))) return false;
    available = false;
    std::free(resident);
    resident = nullptr;
    return true;
}
void StopForExit() {
    stopping.Set();
    for (unsigned i = 0; i < ExitWaitMs && running.Get() && !finished.Get(); ++i) svcSleepThread(1000000);
}
void Shutdown() {
    stopping.Set();
    // 終わらなければ、使っている領域ごと残す（解放しない）。
    if (Join(ShutdownJoinNs)) Release();
}
} // namespace gohan::game::kanji
