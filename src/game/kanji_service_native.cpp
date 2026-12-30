#include "game/kanji_service.hpp"
#include "core/signal.hpp"
#ifdef GOHAN_DEV
#include "core/format.hpp"
#include "core/sync.hpp"
#endif
#include "game/kanji_relocations.hpp"
#include "game/romfs.hpp"
#include <3ds.h>
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <malloc.h>
#include <unistd.h>

extern "C" char *fake_heap_end;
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

// スレッドは起動時に 1 本だけ作って待たせる。threadCreate は呼び出し元のスレッドの私有領域を読むので、
// ゲームのスレッドからは呼べない。
Thread worker = nullptr;
LightEvent wake;
core::Signal stopping, running, finished; // running は受け付けてから Poll・Release が受け取るまで
bool busy = false;                        // running と同じ意味。ゲームのスレッドだけが触る
// 以下は、仕事が無い間はゲームのスレッド、ある間は作業のスレッドだけが触る。
Storage storage;
bool resident = false;
Usage peakUsage;
Region AllocateRegion(void *, std::uint32_t bytes, std::uint32_t alignment) {
    // newlib の memalign は余った前後を内部で返す。ゲーム内ヒープは使わない。
    auto *ptr = static_cast<std::uint8_t *>(memalign(alignment, bytes));
    return {ptr, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(ptr))};
}
void ReleaseRegion(void *, Region region) { std::free(region.bytes); }
constexpr Allocator Memory{nullptr, AllocateRegion, ReleaseRegion};
char16_t reading[TextUnits];
std::size_t readingLength = 0; // 0 は用意だけ
Report last;
bool available = false; // 候補が読める
#ifdef GOHAN_DEV
core::SpinMutex statusMutex;
core::Signal reportedResident;
struct Status {
    Report load, work;
    std::uint32_t loads = 0, peak = 0;
};
Status status;
void PublishWork() {
    core::LockGuard guard(statusMutex);
    if (last.measured) { status.load = last; ++status.loads; }
    status.work = last;
    status.peak = std::max(status.peak, last.peak_resident_bytes);
    reportedResident.Set(resident);
}
// 返却するゲームのスレッドが状態メニューの読み取りを待たないよう、現在値だけを別の印で通知する。
void PublishRelease() { reportedResident.Set(false); }
#endif

std::uint32_t Milliseconds(u64 from) {
    return static_cast<std::uint32_t>((svcGetSystemTick() - from) * 1000 / SYSCLOCK_ARM11);
}

// 本体の NAND にある 2 つの資源: 辞書（共有データ）と、キーボードのコード。
class SystemFile {
  public:
    SystemFile() = default;
    SystemFile(const SystemFile &) = delete;
    ~SystemFile() { if (file_ && R_FAILED(FSFILE_Close(file_))) svcCloseHandle(file_); }
    bool Open(bool code, std::uint32_t bytes) {
        if (file_) return false;
        const u32 title[4] = {code ? 0x0000C002u : 0x00011902u, code ? 0x00040030u : 0x0004009Bu, 0, 0};
        const u32 name[5] = {0, 0, code ? 2u : 0u, code ? 0x646F632Eu : 0u, code ? 0x65u : 0u}; // コードは ".code"
        const FS_Path archive{PATH_BINARY, sizeof(title), title}, path{PATH_BINARY, sizeof(name), name};
        if (R_FAILED(FSUSER_OpenFileDirectly(&file_, ARCHIVE_SAVEDATA_AND_CONTENT, archive, path, FS_OPEN_READ, 0)) || !file_)
            return false;
        u64 size = 0;
        if (R_FAILED(FSFILE_GetSize(file_, &size)) || size != bytes) return false;
        bytes_ = bytes;
        return true;
    }
    romfs::Reader Source() {
        return {this, bytes_, [](void *self, std::uint64_t offset, void *out, std::size_t bytes) {
            auto &f = *static_cast<SystemFile *>(self);
            if (!f.file_ || offset > f.bytes_ || bytes > f.bytes_ - offset) return false;
            u32 got = 0;
            return R_SUCCEEDED(FSFILE_Read(f.file_, &got, offset, out, static_cast<u32>(bytes))) && got == bytes;
        }};
    }
  private:
    Handle file_ = 0;
    std::uint32_t bytes_ = 0;
};

bool ReadSystemFile(bool code, std::uint8_t *out, std::uint32_t bytes, std::uint32_t crc) {
    SystemFile file;
    // コードは、1回で全体を読まないと失敗する。
    return file.Open(code, bytes) && file.Source().Read(0, out, bytes) && Crc32({out, bytes}) == crc;
}

Failure AcquireDictionary() {
    if (storage.AcquireForInput(Memory)) {
        return ReadSystemFile(false, storage.View().dictionary.bytes, DictionaryBytes, DictionaryCrc)
            ? Failure::None : Failure::Dictionary;
    }
    if (!storage.CanScatter()) return Failure::Allocate;
    SystemFile file;
    if (!file.Open(false, DictionaryBytes)) return Failure::Dictionary;
    const auto source = file.Source();
    DictionaryLayout layout;
    if (!InspectDictionaries(source, layout)) return Failure::Layout;
    if (!storage.AcquireScattered(Memory, layout)) return Failure::Allocate;
    return LoadScatteredDictionaries(storage.View(), source, DictionaryCrc)
        ? Failure::None : Failure::Dictionary;
}

void FreeArena() {
#ifdef GOHAN_DEV
    const bool had = storage.Used() != 0;
#endif
    storage.Release(Memory);
    resident = false;
    peakUsage = {};
#ifdef GOHAN_DEV
    if (had) PublishRelease();
#endif
}
#ifdef GOHAN_DEV
// 空きの最大の塊は、取っては返して確かめる（他の確保と重なり得るため開発版だけの近似）。
// 上限は固定の変換領域の大きさではなく、未使用の末尾を含む全ヒープの空き。
void MeasureFree(std::uint32_t &freeKiB, std::uint32_t &largestKiB) {
    const auto info = mallinfo();
    const auto end = reinterpret_cast<std::uintptr_t>(fake_heap_end);
    const auto top = reinterpret_cast<std::uintptr_t>(sbrk(0));
    const std::uint32_t unclaimed = top <= end ? end - top : 0;
    freeKiB = (std::uint32_t(info.fordblks) + unclaimed) / 1024;
    std::uint32_t low = 0, high = freeKiB;
    while (low < high) {
        const auto middle = (low + high + 1) / 2;
        void *probe = std::malloc(middle * 1024);
        const bool obtained = probe != nullptr;
        std::free(probe);
        if (obtained) low = middle; else high = middle - 1;
    }
    largestKiB = low;
}
#endif
Failure Load() {
#ifdef GOHAN_DEV
    last.measured = true;
    MeasureFree(last.free_kib, last.largest_kib);
#endif
    Failure failure = AcquireDictionary();
    if (failure != Failure::None) {
        // 個別辞書の読み込み途中で失敗した時も、カーネルへは何も渡さず全領域を返す。
        FreeArena();
#ifdef GOHAN_DEV
        MeasureFree(last.after_free_kib, last.after_largest_kib);
#endif
        return failure;
    }
    const auto arena = storage.View();
    if (!ReadSystemFile(true, arena.context.bytes, SourceBytes, SourceCrc)) failure = Failure::Code;
    else failure = Prepare(arena, Known, Native,
#ifdef GOHAN_DEV
                           &peakUsage
#else
                           nullptr
#endif
    );
    if (failure != Failure::None) { last.usage = peakUsage; FreeArena(); }
    else resident = true;
#ifdef GOHAN_DEV
    MeasureFree(last.after_free_kib, last.after_largest_kib);
#endif
    return failure;
}

void Work() {
    if (!resident) {
        const auto from = svcGetSystemTick();
        last.failure = Load();
        last.prepare_failure = last.failure;
        last.prepare_ms = Milliseconds(from);
    }
    if (last.failure == Failure::None && readingLength) {
        const auto from = svcGetSystemTick();
        last.failure = Convert(storage.View(), {reading, readingLength}, Native,
#ifdef GOHAN_DEV
                               &peakUsage
#else
                               nullptr
#endif
        );
        last.convert_ms = Milliseconds(from);
        last.converted = last.failure == Failure::None;
        // スタックが溢れたら隣の文脈も壊れているかもしれない。次は用意からやり直す。
        if (last.failure == Failure::Stack) { last.usage = peakUsage; FreeArena(); }
    }
    last.resident_bytes = storage.Used();
    last.blocks = storage.Blocks();
    last.peak_resident_bytes = storage.Peak();
    if (resident) last.usage = peakUsage;
#ifdef GOHAN_DEV
    PublishWork();
#endif
}
void WorkerMain(void *) {
    for (;;) {
        LightEvent_Wait(&wake);
        if (stopping.Get()) { finished.Set(); return; }
        Work();
        finished.Set();
    }
}

bool Start(std::span<const char16_t> text) {
    if (!worker || busy) return false;
    // 終了の合図と入れ違いにならないよう、先に running を見せてから stopping を確かめる（StopForExit は逆の順）。
    finished.Set(false);
    running.Set();
    __dmb();
    if (stopping.Get()) { running.Set(false); return false; }
    std::copy(text.begin(), text.end(), reading);
    readingLength = text.size();
    last = {};
    available = false;
    busy = true;
    LightEvent_Signal(&wake);
    return true;
}
bool Settle() {
    if (!busy || !finished.Get()) return false;
    busy = false;
    running.Set(false);
    return true;
}
} // namespace

bool Wire() {
    LightEvent_Init(&wake, RESET_ONESHOT);
    worker = threadCreate(WorkerMain, nullptr, WorkerStack, WorkerPriority, -2, false);
    return worker != nullptr;
}
bool Preload() { return !busy && !resident && Start({}); }
bool Request(std::span<const char16_t> text) { return !text.empty() && text.size() < TextUnits && Start(text); }
bool Poll(Report &report) {
    if (!Settle()) return false;
    available = last.converted;
    report = last;
    return true;
}
bool Busy() { return busy; }
bool Resident() { return !busy && resident; }
const Output *Candidates() { return !busy && resident && available ? &Results(storage.View()) : nullptr; }
bool Release() {
    if (busy && !Settle()) return false;
    available = false;
    FreeArena();
    return true;
}
void StopForExit() {
    stopping.Set();
    __dmb();
    for (unsigned i = 0; i < ExitWaitMs && running.Get() && !finished.Get(); ++i) svcSleepThread(1000000);
}
#ifdef GOHAN_DEV
void AppendStatus(core::TextWriter &writer) {
    // メニューがゲームを停止している場合でも待たずに戻る。測定のための大きな確保は作業スレッドだけ。
    if (!statusMutex.TryLock()) { writer.Append("漢字変換: 測定中"); return; }
    const auto snapshot = status;
    const bool held = reportedResident.Get();
    statusMutex.Unlock();
    writer.Append("漢字変換: 確保 ").Unsigned(snapshot.loads)
        .Append(" / 保持 ").Unsigned(held ? snapshot.work.resident_bytes : 0).Append(" B / 最大 ").Unsigned(snapshot.peak).Append(" B\n");
    if (running.Get() && !finished.Get()) writer.Append("漢字変換: 作業中（前回の値）\n");
    if (!snapshot.load.measured) { writer.Append("漢字変換: 未測定"); return; }
    const auto &r = snapshot.load;
    writer.Append("確保前 空き/最大 ").Unsigned(r.free_kib).Append("/").Unsigned(r.largest_kib)
        .Append(" KiB / 確保後 ").Unsigned(r.after_free_kib).Append("/").Unsigned(r.after_largest_kib)
        .Append(" KiB / 結果 ").Unsigned(static_cast<std::uint32_t>(r.prepare_failure)).Append(" / ブロック ").Unsigned(r.blocks).Append("\n");
    const auto &lastWork = snapshot.work;
    writer.Append("じしょ ").Unsigned(lastWork.usage.dictionary_bytes).Append(" B / スタック ")
        .Unsigned(lastWork.usage.stack_peak_bytes).Append(" B / 結果 ")
        .Unsigned(static_cast<std::uint32_t>(lastWork.failure));
}
#endif
void Shutdown() {
    stopping.Set();
    if (!worker) return;
    LightEvent_Signal(&wake);
    // 戻り値が正の「時間切れ」もある。終わらなければ、使っている領域ごと残す（解放しない）。
    // スレッド自身の領域は、終わる間際まで触られるので返さない（終了の時だけ）。
    if (threadJoin(worker, ShutdownJoinNs) != 0) return;
    FreeArena();
}
} // namespace gohan::game::kanji
