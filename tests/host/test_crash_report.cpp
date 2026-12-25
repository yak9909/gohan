// ゲームが止まった時の記録の組み立て。
#include "core/crash_report.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gohan::core;
using namespace gohan::core::crash;

namespace {
// 本体のコード、モジュール、プラグイン、スタックだけがあるメモリ。ほかは空き。
constexpr Region Map[] = {{0x00100000, 0x500000, 5, 0}, {0x00B02000, 0x84000, 5, 0}, {0x07000000, 0x200000, 7, 0}, {0x0FFFC000, 0x4000, 3, 0}};
bool Query(std::uint32_t at, Region &out) {
    std::uint32_t begin = 0, end = 0xFFFFFFFF;
    for (const auto &r : Map) {
        if (at >= r.base && at < r.base + r.size) { out = r; return true; }
        if (r.base + r.size <= at) begin = r.base + r.size;
        else if (r.base > at && r.base < end) end = r.base;
    }
    out = {begin, end - begin, 0, 0};
    return true;
}
std::uint32_t Word(std::uint32_t at) {
    Region r;
    assert(!(at & 3) && Query(at, r) && r.permissions & 1); // 読めない所は、読みに来ない
    return at ^ 0xA5000000;
}
constexpr Memory memory{Query, Word};
constexpr Plugin plugin{0x07000100, 0x0716851C, 0x1234ABCD, 0x00100000, 0x04000000};
} // namespace

int main() {
    // 1970-01-01 は 1900-01-01 から 25567 日
    const auto day = [](std::uint64_t d) { return DateOf(d * 86400000); };
    auto d = day(0);
    assert(d.year == 1900 && d.month == 1 && d.day == 1);
    d = day(25567);
    assert(d.year == 1970 && d.month == 1 && d.day == 1);
    d = day(25567 + 19782); // 2024-02-29
    assert(d.year == 2024 && d.month == 2 && d.day == 29);
    d = DateOf((25567ull + 20812) * 86400000 + (17 * 3600 + 5 * 60 + 9) * 1000 + 999); // 2026-12-25
    assert(d.year == 2026 && d.month == 12 && d.day == 25 && d.hour == 17 && d.minute == 5 && d.second == 9);
    assert(Crc32(reinterpret_cast<const std::uint8_t *>("123456789"), 9) == 0xCBF43926);

    assert(PlaceOf(memory, plugin, 0x070FD410) == Place::Plugin && PlaceOf(memory, plugin, 0x00123456) == Place::Game);
    assert(PlaceOf(memory, plugin, 0x00B46FCC) == Place::Module && PlaceOf(memory, plugin, 0) == Place::Elsewhere && PlaceOf(memory, plugin, 0x0FFFF000) == Place::Elsewhere);
    assert(Readable(memory, 0x0FFFFFF0, 16) && !Readable(memory, 0x0FFFFFF4, 16) && !Readable(memory, 0xFFFFFFF8, 16) && !Readable(memory, 0x08000000, 4));

    // 書き込めない所に書いて止まった時
    Fault f;
    f.kind = Kind::Data; f.status = 0x80D; f.address = 0x00B46FCC;
    f.registers[0] = 0x00B46FCC; f.registers[1] = 0x0FFFFCDD; f.registers[7] = 1;
    f.registers[13] = 0x0FFFFCC0; f.registers[14] = 0x070A0B08; f.registers[15] = 0x070FD410;
    static char text[16 * 1024];
    TextWriter out(text, sizeof(text));
    Write(out, f, memory, plugin, d, 0);
    const std::string s(text);
    const auto has = [&](const char *line) { return s.find(line) != std::string::npos; };
    assert(out.Complete() && s.starts_with("gohan-crash 1\ntime 2026-12-25 17:05:09\nplugin 07000100 0716851C 1234ABCD\n"));
    assert(has("\nkind data 0000080D 00B46FCC 00000000\n") && has("\nroom 00\n") && has("\npc 070FD410\n") && has("\nlr 070A0B08\n"));
    assert(has("\ncode 00100000 00500000\n") && has("\ncode 00B02000 00084000\n") && !has("\ncode 07000000"));
    assert(has("\nat-pc 070FD3F0 :") && has("\nstack 0FFFFCC0 : AAFFFCC0") && has("\nstack 0FFFFFE0 :") && !has("\nstack 10000000"));
    assert(has("\nr0 00B46FCC : ") && has("\nr1 0FFFFCDC : ") && !has("\nr7 00000001 :"));

    // でたらめな値でも、読めない所には触らない
    Fault broken;
    for (auto &r : broken.registers) r = 0xFFFFFFFF;
    TextWriter again(text, sizeof(text));
    Write(again, broken, memory, plugin, d, 0xA5);
    assert(again.Complete() && std::string(text).find("kind unknown") != std::string::npos && std::string(text).find("\nstack") == std::string::npos);
    std::puts("crash_report OK");
}
