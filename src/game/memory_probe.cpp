#include "game/memory_probe.hpp"
#ifdef GOHAN_DEV
#include <3ds.h>
#include <csvc.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <memory>
#include <new>

namespace gohan::game::memory_probe {
namespace {
constexpr std::uintptr_t RegionSizes = 0x1FF80040; // 設定ページ: アプリ・システム・基本の 3 つの領域の大きさ
constexpr const char *RegionNames[] = {"アプリ", "システム", "基本"};
constexpr u32 Regions[] = {MEMOP_REGION_APP, MEMOP_REGION_SYSTEM, MEMOP_REGION_BASE};

[[gnu::format(printf, 2, 3)]] void Line(std::string &log, const char *format, ...) {
    char text[160];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    log += text;
    log += '\n';
}
bool Works(u32 address, u32 size) { // 書いて読み返す
    auto *const words = reinterpret_cast<u32 *>(address);
    const u32 at[] = {0, 16, size / 4 - 1};
    for (const u32 i : at) words[i] = 0xA5000000u | i;
    GSPGPU_FlushDataCache(words, size); // メモリまで届かせてから読み直す
    bool ok = true;
    for (const u32 i : at) ok = ok && words[i] == (0xA5000000u | i);
    return ok;
}
void Block(std::string &log, const char *name, u32 address, u32 size) {
    if (!address) return Line(log, "%s %luKB 失敗", name, size / 1024);
    const bool works = Works(address, size);
    Line(log, "%s %luKB %08lX 物理%08lX %s", name, size / 1024, address,
         osConvertVirtToPhys(reinterpret_cast<void *>(address)), works ? "OK" : "読み書きNG");
}
u32 Used(unsigned region) { // 0 アプリ・1 システム・2 基本
    s64 value = 0;
    svcGetSystemInfo(&value, 0, s32(region + 1));
    return u32(value);
}
u32 FreeAddress(u32 need) { // プラグインの近くの、何も無い番地
    MemInfo info;
    PageInfo page;
    for (u32 at = 0x0E000000; at < 0x14000000; at = info.base_addr + info.size) {
        if (R_FAILED(svcQueryMemory(&info, &page, at)) || !info.size) return 0;
        if (info.state == MEMSTATE_FREE && info.base_addr >= 0x0E000000 && info.size >= need) return info.base_addr;
    }
    return 0;
}
} // namespace

void Run(std::string &log, Save save) {
    Line(log, "[領域] 大きさ / 使用 / 空き");
    for (unsigned i = 0; i < 3; ++i) {
        const u32 size = reinterpret_cast<const u32 *>(RegionSizes)[i], used = Used(i);
        Line(log, "%s %luKB / %luKB / %ldKB", RegionNames[i], size / 1024, used / 1024, (s32(size) - s32(used)) / 1024);
    }
    save(log);
    Line(log, "[直に借りる]");
    for (const u32 size : {0x1000u, 0x10000u, 0x80000u, 0x200000u}) {
        u32 address = 0, ignored;
        const Result result = svcControlMemory(&address, 0, 0, size, MEMOP_ALLOC_LINEAR, MEMPERM_READWRITE);
        if (R_FAILED(result)) Line(log, "%luKB 失敗 %08lX", size / 1024, result);
        else {
            Block(log, "確保", address, size);
            Line(log, "返却 %08lX", svcControlMemory(&ignored, address, 0, size, MEMOP_FREE, MemPerm(0)));
        }
        save(log);
    }
    for (unsigned i = 0; i < 3; ++i) {
        Line(log, "[領域を指定: %s]", RegionNames[i]);
        for (const u32 size : {0x10000u, 0x40000u, 0x100000u}) {
            u32 address = 0, ignored;
            const Result result = svcControlMemoryEx(&address, 0, 0, size, MemOp(MEMOP_ALLOC_LINEAR | Regions[i]), MEMPERM_READWRITE, false);
            if (R_FAILED(result)) Line(log, "%luKB 失敗 %08lX", size / 1024, result);
            else {
                Block(log, "確保", address, size);
                Line(log, "返却 %08lX", svcControlMemoryEx(&ignored, address, 0, size, MEMOP_FREE, MemPerm(0), false));
            }
            save(log);
        }
    }
    Line(log, "[空いた番地へ置く]");
    constexpr u32 Size = 0x40000;
    // 番地は必ず渡す。0 を渡すと番地 0 へ貼ってしまう。
    if (const u32 at = FreeAddress(0x100000); !at) Line(log, "空いた番地がありません");
    else {
        u32 address = 0, ignored;
        const u32 before = Used(1);
        const Result result = svcControlMemoryUnsafe(&address, at, Size, MemOp(MEMOP_ALLOC_LINEAR | MEMOP_REGION_SYSTEM), MEMPERM_READWRITE);
        if (R_FAILED(result)) Line(log, "%08lX 失敗 %08lX", at, result);
        else {
            const u32 during = Used(1);
            Block(log, "確保", at, Size);
            Line(log, "物理(Luma) %08lX", svcConvertVAToPA(reinterpret_cast<void *>(at), false));
            Line(log, "返却 %08lX", svcControlMemoryUnsafe(&ignored, at, Size, MEMOP_FREE, MemPerm(0)));
            Line(log, "システムの使用 %luKB → %luKB → %luKB", before / 1024, during / 1024, Used(1) / 1024);
        }
    }
    save(log);
    Line(log, "[プラグインのヒープ]");
    const std::unique_ptr<u8[]> own(new (std::nothrow) u8[0x10000]);
    Block(log, "確保", u32(reinterpret_cast<std::uintptr_t>(own.get())), 0x10000);
    if (own) Line(log, "キャッシュの書き戻し %08lX", GSPGPU_FlushDataCache(own.get(), 0x100));
    save(log);
}
void RunAllocators(std::string &log, Save save) {
    Line(log, "[libctru の空き]");
    save(log);
    Line(log, "linear %luKB", linearSpaceFree() / 1024);
    save(log);
    Line(log, "VRAM %luKB", vramSpaceFree() / 1024);
    save(log);
    for (const u32 size : {0x1000u, 0x10000u, 0x80000u, 0x200000u}) {
        void *const p = linearAlloc(size);
        Block(log, "linear", u32(reinterpret_cast<std::uintptr_t>(p)), size);
        if (p) linearFree(p);
        save(log);
    }
    void *p = linearMemAlign(0x10000, 0x80);
    Block(log, "linear(0x80境界)", u32(reinterpret_cast<std::uintptr_t>(p)), 0x10000);
    if (p) linearFree(p);
    save(log);
    p = vramAlloc(0x10000); // CPU からは読み書きしない
    Line(log, "VRAM 64KB %08lX", u32(reinterpret_cast<std::uintptr_t>(p)));
    if (p) vramFree(p);
    save(log);
}
} // namespace gohan::game::memory_probe
#endif
