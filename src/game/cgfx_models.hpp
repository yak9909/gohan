#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gohan::game::cgfx {
// 読み込んだ直後の CGFX の像から、index 番のモデルの名前を写す（番号が範囲の外なら 0 番）。返り値はモデルの数、壊れていれば 0。
// 欄の値はその欄からの相対。資源の準備は像を書き換えるので、その前に読む。
inline unsigned ModelName(const std::uint8_t *data, std::size_t bytes, unsigned index, char *out, std::size_t capacity) {
    const auto word = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, data + at, 4); return v; };
    const auto fits = [&](std::size_t at, std::size_t size) { return at <= bytes && size <= bytes - at; };
    const auto follow = [&](std::size_t at) -> std::size_t {
        const auto offset = static_cast<std::int32_t>(word(at));
        return offset > 0 && fits(at, static_cast<std::size_t>(offset)) ? at + static_cast<std::size_t>(offset) : 0;
    };
    if (!data || !out || !capacity || !fits(0, 0x24) || std::memcmp(data, "CGFX", 4)) return 0;
    const auto count = word(0x1C);
    const auto table = follow(0x20);
    if (!count || count > 4096 || !table || !fits(table, 0x1C + 16 * std::size_t(count)) ||
        std::memcmp(data + table, "DICT", 4) || word(table + 8) != count) return 0;
    const auto name = follow(table + 0x1C + 16 * std::size_t(index < count ? index : 0) + 8);
    if (!name) return 0;
    for (std::size_t i = 0; i < capacity && fits(name + i, 1); ++i) {
        out[i] = static_cast<char>(data[name + i]);
        if (!out[i]) return i ? count : 0;
    }
    return 0;
}
} // namespace gohan::game::cgfx
