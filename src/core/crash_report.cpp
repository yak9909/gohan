#include "core/crash_report.hpp"
#include <algorithm>

namespace gohan::core::crash {
namespace {
constexpr unsigned StackWords = 640, CodeWords = 16, NearWords = 8, WordsPerLine = 8, Modules = 48;
constexpr const char *Kinds[] = {"fetch", "data", "undefined", "vfp", "unknown"};
constexpr const char *Names[] = {"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc", "cpsr"};

TextWriter &Hex(TextWriter &out, std::uint32_t value) { return out.Append(" ").Unsigned(value, 16, 8); }
// 読める所だけを、番地を頭に付けて並べる。
void Words(TextWriter &out, const Memory &memory, const char *name, std::uint32_t at, unsigned count) {
    at &= ~3u;
    for (unsigned i = 0; i < count; i += WordsPerLine) {
        const unsigned line = std::min(WordsPerLine, count - i);
        if (!Readable(memory, at + i * 4, line * 4)) return;
        Hex(out.Append(name), at + i * 4).Append(" :");
        for (unsigned k = 0; k < line; ++k) Hex(out, memory.word(at + (i + k) * 4));
        out.Append("\n");
    }
}
} // namespace

Date DateOf(std::uint64_t milliseconds) {
    const std::uint64_t seconds = milliseconds / 1000;
    const auto rest = std::uint32_t(seconds % 86400);
    // 1900-01-01 からの日数を、3 月始まりの年で数える（うるう日が年の終わりに来る）。
    const auto days = std::uint32_t(seconds / 86400) + 693901; // 0000-03-01 から
    const std::uint32_t era = days / 146097, of_era = days % 146097;
    const std::uint32_t year = (of_era - of_era / 1460 + of_era / 36524 - of_era / 146096) / 365;
    const std::uint32_t day = of_era - (365 * year + year / 4 - year / 100), month = (5 * day + 2) / 153;
    return {era * 400 + year + (month >= 10), month < 10 ? month + 3 : month - 9, day - (153 * month + 2) / 5 + 1, rest / 3600, rest / 60 % 60, rest % 60};
}
std::uint32_t Crc32(const std::uint8_t *data, std::size_t size) {
    std::uint32_t crc = ~0u;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}
bool Readable(const Memory &memory, std::uint32_t address, std::uint32_t bytes) {
    Region region;
    return address + bytes > address && memory.region(address, region) && region.permissions & 1 && address >= region.base &&
           bytes <= region.size && address - region.base <= region.size - bytes;
}
Place PlaceOf(const Memory &memory, const Plugin &plugin, std::uint32_t address) {
    if (address >= plugin.begin && address < plugin.end) return Place::Plugin;
    Region region;
    if (address < plugin.game || address >= plugin.modules_end || !memory.region(address, region) || !(region.permissions & 4)) return Place::Elsewhere;
    return region.base == plugin.game ? Place::Game : Place::Module;
}
void Write(TextWriter &out, const Fault &fault, const Memory &memory, const Plugin &plugin, const Date &date, unsigned room) {
    out.Append("gohan-crash 1\ntime ").Unsigned(date.year, 10, 4).Append("-").Unsigned(date.month, 10, 2).Append("-").Unsigned(date.day, 10, 2);
    out.Append(" ").Unsigned(date.hour, 10, 2).Append(":").Unsigned(date.minute, 10, 2).Append(":").Unsigned(date.second, 10, 2);
    Hex(Hex(Hex(out.Append("\nplugin"), plugin.begin), plugin.end), plugin.crc);
    Hex(Hex(Hex(out.Append("\nkind ").Append(Kinds[std::min<std::size_t>(std::size_t(fault.kind), std::size(Kinds) - 1)]), fault.status), fault.address), fault.vfp);
    out.Append("\nroom ").Unsigned(room, 16, 2).Append("\n");
    for (unsigned i = 0; i < std::size(Names); ++i) Hex(out.Append(Names[i]), fault.registers[i]).Append("\n");
    // 実行できる領域。屋内・屋外などのモジュールは、読み込む場所が毎回変わる。大きさで見分ける。
    Region region;
    std::uint32_t at = plugin.game;
    for (unsigned i = 0, count = 0; i < 4096 && count < Modules && at < plugin.modules_end && memory.region(at, region) && region.size; ++i) {
        if (region.permissions & 4) {
            Hex(Hex(out.Append("code"), region.base), region.size).Append("\n");
            ++count;
        }
        if (region.base + region.size <= at) break;
        at = region.base + region.size;
    }
    Words(out, memory, "at-pc", fault.Pc() - CodeWords * 2, CodeWords);
    Words(out, memory, "at-lr", fault.Lr() - CodeWords * 2, CodeWords);
    // スタックは下から上へ。途中で領域が切れたら、そこまで。
    Words(out, memory, "stack", fault.Sp(), StackWords);
    for (unsigned i = 0; i < 13; ++i) if (fault.registers[i] >= plugin.game) Words(out, memory, Names[i], fault.registers[i], NearWords);
}
} // namespace gohan::core::crash
