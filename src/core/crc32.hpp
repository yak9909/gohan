#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace gohan::core {
// 表引きの CRC32。数百 KB を、ゲームを止めずに確かめる時に使う。
inline std::uint32_t Crc32(std::span<const std::uint8_t> bytes) {
    static constexpr auto Table = [] {
        std::array<std::uint32_t, 256> table{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            auto value = i;
            for (unsigned bit = 0; bit < 8; ++bit) value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
            table[i] = value;
        }
        return table;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const auto byte : bytes) crc = (crc >> 8) ^ Table[(crc ^ byte) & 0xFF];
    return ~crc;
}
} // namespace gohan::core
