#include "game/crash_screen.hpp"
#include "core/crash_report.hpp"
#include "game/memory_image.hpp"
#include "game/generated/api.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstdio>
#include <cstring>

extern "C" const std::uint8_t __start__[], __exidx_start[]; // 自分のコードと定数の範囲（リンカーが置く）

namespace gohan::game::crash_screen {
namespace {
using namespace CTRPluginFramework;
namespace crash = core::crash;
constexpr const char *Folder = "/luma/plugins/gohan/common/crash";
constexpr std::size_t Capacity = 16 * 1024;
constexpr std::uint32_t GameBegin = 0x00100000, ModulesEnd = 0x04000000;

void (*more)(core::TextWriter &) = nullptr;
char text[Capacity]; // 止まった後はヒープを当てにしない
char file[96];
bool begun = false, saved = false;
unsigned stack_row = 0; // 下画面のスタックの、一番上の行
constexpr unsigned StackRows = 7, StackLast = 153; // 見せる行数、めくれる終わり（記録と同じ 160 行）
crash::Fault fault;
crash::Plugin plugin;

bool QueryRegion(std::uint32_t address, crash::Region &out) {
    MemInfo info{};
    PageInfo page{};
    if (R_FAILED(svcQueryMemory(&info, &page, address))) return false;
    out = {info.base_addr, info.size, info.perm, info.state};
    return true;
}
std::uint32_t ReadWord(std::uint32_t address) { return *reinterpret_cast<const std::uint32_t *>(address); }
constexpr crash::Memory memory{QueryRegion, ReadWord};

// ファイルの部品はヒープを使うので、OS の口をそのまま使う。
bool Save(std::size_t size) {
    FS_Archive card;
    if (R_FAILED(FSUSER_OpenArchive(&card, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) return false;
    char part[sizeof(file)];
    std::snprintf(part, sizeof(part), "%s/", Folder);
    for (char *slash = std::strchr(part + 1, '/'); slash; slash = std::strchr(slash + 1, '/')) {
        *slash = 0;
        FSUSER_CreateDirectory(card, fsMakePath(PATH_ASCII, part), 0); // あれば失敗するだけ
        *slash = '/';
    }
    Handle handle = 0;
    bool ok = false;
    if (R_SUCCEEDED(FSUSER_OpenFile(&handle, card, fsMakePath(PATH_ASCII, file), FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) {
        u32 written = 0;
        ok = R_SUCCEEDED(FSFILE_SetSize(handle, size)) && R_SUCCEEDED(FSFILE_Write(handle, &written, 0, text, size, FS_WRITE_FLUSH)) && written == size;
        FSFILE_Close(handle);
    }
    FSUSER_CloseArchive(card);
    return ok;
}
#ifdef GOHAN_DEV
// 開発版: メモリを丸ごと残す。デバッガーで止めた時と同じ所を、後から PC で見られる。最新の 1 回分だけを上書きする。
namespace image = memory_image;
constexpr const char *ImageFile = "/luma/plugins/gohan/common/crash/memory.bin";
constexpr std::uint32_t Chunk = 0x100000;
image::Part parts[image::MaxParts];
char bounce[16 * 1024]; // そのまま渡せない領域は、ここへ写してから書く
enum class Kept : std::uint8_t { No, Yes, NoSpace, Failed };
Kept kept = Kept::No;

bool Put(Handle handle, std::uint64_t offset, const void *data, std::uint32_t size) {
    u32 written = 0;
    return R_SUCCEEDED(FSFILE_Write(handle, &written, offset, data, size, 0)) && written == size;
}
bool PutPart(Handle handle, const image::Part &part) {
    for (std::uint32_t done = 0; done < part.size;) {
        const std::uint32_t size = part.size - done < Chunk ? part.size - done : Chunk;
        const auto *from = reinterpret_cast<const char *>(part.address + done);
        if (!Put(handle, part.offset + done, from, size)) {
            for (std::uint32_t at = 0; at < size; at += sizeof(bounce)) {
                const std::uint32_t some = size - at < sizeof(bounce) ? size - at : sizeof(bounce);
                std::memcpy(bounce, from + at, some);
                if (!Put(handle, part.offset + done + at, bounce, some)) return false;
            }
        }
        done += size;
    }
    return true;
}
Kept KeepMemory(std::uint32_t &total) {
    const unsigned count = image::Collect(memory, parts, total);
    FS_Archive card;
    if (!count || R_FAILED(FSUSER_OpenArchive(&card, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) return Kept::Failed;
    Kept result = Kept::Failed;
    FSUSER_DeleteFile(card, fsMakePath(PATH_ASCII, ImageFile)); // 前の回の物。先に消して、空きに数える
    u64 space = 0;
    Handle handle = 0;
    if (R_SUCCEEDED(FSUSER_GetFreeBytes(&space, card)) && space < std::uint64_t(total) + Chunk) result = Kept::NoSpace;
    else if (R_SUCCEEDED(FSUSER_OpenFile(&handle, card, fsMakePath(PATH_ASCII, ImageFile), FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) {
        image::Header header{};
        header.version = 1;
        header.count = count;
        header.total = total;
        std::snprintf(header.record, sizeof(header.record), "%s", std::strrchr(file, '/') + 1);
        bool ok = R_SUCCEEDED(FSFILE_SetSize(handle, total)) && Put(handle, 0, &header, sizeof(header)) &&
                  Put(handle, sizeof(header), parts, count * sizeof(parts[0]));
        for (unsigned i = 0; ok && i < count; ++i) ok = PutPart(handle, parts[i]);
        std::memcpy(header.magic, image::Magic, sizeof(header.magic));
        ok = ok && Put(handle, 0, &header, sizeof(header)) && R_SUCCEEDED(FSFILE_Flush(handle));
        FSFILE_Close(handle);
        if (ok) result = Kept::Yes;
        else FSUSER_DeleteFile(card, fsMakePath(PATH_ASCII, ImageFile));
    }
    FSUSER_CloseArchive(card);
    return result;
}
void DrawKeeping() {
    const Color back(24, 26, 34);
    for (int i = 0; i < 2; ++i) { // 表と裏の両方
        const Screen &top = OSD::GetTopScreen(), &bottom = OSD::GetBottomScreen();
        top.DrawRect(0, 0, 400, 240, back);
        top.DrawSysfont("ゲームが止まりました", 16, 14, Color(255, 110, 110));
        top.DrawSysfont("メモリをSDカードに保存しています", 16, 60);
        top.DrawSysfont("終わるまで電源を切らないでください", 16, 80);
        bottom.DrawRect(0, 0, 320, 240, back);
        OSD::SwapBuffers();
    }
}
void KeepMemoryToo(core::TextWriter &out) {
    DrawKeeping();
    const std::uint64_t from = osGetTime();
    std::uint32_t total = 0;
    kept = KeepMemory(total);
    static constexpr const char *Results[] = {"no", "ok", "no-space", "failed"};
    out.Append("memory ").Append(Results[unsigned(kept)]).Append(" ").Unsigned(total).Append(" ").Unsigned(std::uint32_t(osGetTime() - from)).Append("\nend\n");
    saved = Save(out.Size()) || saved;
}
#endif
void Begin(const ERRF_ExceptionInfo &info, const CpuRegisters &regs) {
    fault.kind = info.type <= ERRF_EXCEPTION_VFP ? crash::Kind(info.type) : crash::Kind::Unknown;
    fault.status = info.fsr;
    fault.address = info.far;
    fault.vfp = info.fpexc;
    std::memcpy(fault.registers, regs.r, sizeof(regs.r));
    fault.registers[13] = regs.sp;
    fault.registers[14] = regs.lr;
    fault.registers[15] = regs.pc;
    fault.registers[16] = regs.cpsr;
    plugin.begin = std::uint32_t(reinterpret_cast<std::uintptr_t>(__start__));
    plugin.end = std::uint32_t(reinterpret_cast<std::uintptr_t>(__exidx_start));
    plugin.game = GameBegin;
    plugin.modules_end = ModulesEnd;
    plugin.crc = crash::Crc32(__start__, plugin.end - plugin.begin);
    const auto date = crash::DateOf(osGetTime());
    std::snprintf(file, sizeof(file), "%s/%04u%02u%02u-%02u%02u%02u.txt", Folder, date.year, date.month, date.day, date.hour, date.minute, date.second);
    core::TextWriter out(text, sizeof(text));
    crash::Write(out, fault, memory, plugin, date, *reinterpret_cast<const std::uint8_t *>(generated::g_CurrentRoomId_addr));
    saved = Save(out.Size());
    if (more) {
        more(out);
        saved = Save(out.Size()) || saved;
    }
#ifdef GOHAN_DEV
    KeepMemoryToo(out);
#endif
}
const char *What() {
    switch (fault.kind) {
    case crash::Kind::Data: return "読み書きできない場所に触りました";
    case crash::Kind::Fetch: return "実行できない場所へ飛びました";
    case crash::Kind::Undefined: return "知らない命令に当たりました";
    case crash::Kind::Vfp: return "小数の計算で止まりました";
    default: return "理由の分からない停止です";
    }
}
const char *Where(std::uint32_t address) {
    switch (crash::PlaceOf(memory, plugin, address)) {
    case crash::Place::Plugin: return "gohan";
    case crash::Place::Game: return "ゲーム";
    case crash::Place::Module: return "ゲームのモジュール";
    default: return "不明な場所";
    }
}
void Draw() {
    const Color back(24, 26, 34), red(255, 110, 110), soft(180, 186, 200);
    const Screen &top = OSD::GetTopScreen(), &bottom = OSD::GetBottomScreen();
    char line[128];
    top.DrawRect(0, 0, 400, 240, back);
    top.DrawSysfont("ゲームが止まりました", 16, 14, red);
    top.DrawSysfont(What(), 16, 44);
    std::snprintf(line, sizeof(line), "場所: %s  %08lX", Where(fault.Pc()), static_cast<unsigned long>(fault.Pc()));
    top.DrawSysfont(line, 16, 64);
    if (fault.kind == crash::Kind::Data) {
        std::snprintf(line, sizeof(line), "触った番地: %08lX", static_cast<unsigned long>(fault.address));
        top.DrawSysfont(line, 16, 84);
    }
    top.DrawSysfont(saved ? "記録をSDカードに保存しました" : "記録を保存できませんでした", 16, 114, saved ? Color::White : red);
    if (saved) {
        top.Draw(std::strrchr(file, '/') + 1, 16, 136, soft, back);
        top.DrawSysfont("次にFTPでつなぐと、PCが受け取ります", 16, 150, soft);
    }
#ifdef GOHAN_DEV
    static constexpr const char *Memory[] = {"", "メモリも保存しました", "SDカードの空きが足りず、メモリは保存できませんでした", "メモリは保存できませんでした"};
    top.DrawSysfont(Memory[unsigned(kept)], 16, 172, kept == Kept::Yes ? soft : red);
#endif
    top.DrawSysfont("B: HOMEへ    X: 本体を再起動    Y: Lumaの画面", 16, 206);

    bottom.DrawRect(0, 0, 320, 240, back);
    static constexpr const char *Names[] = {"R0 ", "R1 ", "R2 ", "R3 ", "R4 ", "R5 ", "R6 ", "R7 ", "R8 ", "R9 ", "R10", "R11", "R12", "SP ", "LR ", "PC ", "PSR"};
    for (unsigned i = 0; i < 17; ++i) {
        std::snprintf(line, sizeof(line), "%s %08lX", Names[i], static_cast<unsigned long>(fault.registers[i]));
        bottom.Draw(line, i % 2 ? 168 : 16, 10 + i / 2 * 14, Color::White, back);
    }
    bottom.DrawSysfont("スタック（上下でめくる）", 16, 138, soft);
    for (unsigned i = 0; i < StackRows; ++i) {
        const std::uint32_t offset = (stack_row + i) * 16, at = (fault.Sp() & ~3u) + offset;
        if (!crash::Readable(memory, at, 16)) break;
        std::snprintf(line, sizeof(line), "+%03lX %08lX %08lX %08lX %08lX", static_cast<unsigned long>(offset), static_cast<unsigned long>(ReadWord(at)),
                      static_cast<unsigned long>(ReadWord(at + 4)), static_cast<unsigned long>(ReadWord(at + 8)), static_cast<unsigned long>(ReadWord(at + 12)));
        bottom.Draw(line, 16, 156 + i * 11, soft, back);
    }
    OSD::SwapBuffers();
}
Process::ExceptionCallbackState OnException(ERRF_ExceptionInfo *info, CpuRegisters *regs) {
    if (!begun) {
        begun = true;
        Begin(*info, *regs);
    }
    Draw();
    Controller::Update();
    if (Controller::IsKeyPressed(Key::B)) return Process::EXCB_RETURN_HOME;
    if (Controller::IsKeyPressed(Key::X)) return Process::EXCB_REBOOT;
    if (Controller::IsKeyPressed(Key::Y)) return Process::EXCB_DEFAULT_HANDLER;
    if (Controller::IsKeyDown(Key::Down) && stack_row < StackLast && crash::Readable(memory, (fault.Sp() & ~3u) + (stack_row + StackRows) * 16, 16)) ++stack_row;
    if (Controller::IsKeyDown(Key::Up) && stack_row) --stack_row;
    svcSleepThread(30'000'000);
    return Process::EXCB_LOOP;
}
} // namespace

void Install(void (*extra)(core::TextWriter &)) {
    more = extra;
    Process::ThrowOldExceptionOnCallbackException = true; // この画面の中でまた止まったら、Luma に元の理由を出させる
    Process::exceptionCallback = OnException;
}
} // namespace gohan::game::crash_screen
