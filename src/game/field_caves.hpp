#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace gohan::game::field_caves {
struct Allocation { const char *name; std::size_t offset; std::size_t words; };
// 詰め物の先頭からの距離。全ての割り当てはこの表で管理する。
inline constexpr Allocation kAllocations[] = {
    {"Tree", 0x3E8, 40}, {"DigHoles", 0x4E8, 42},
    {"DigScrape", 0x5E8, 15}, {"DigDirt", 0x668, 19},
    {"CameraHold", 0x6B4, 3},
};
constexpr bool ValidAllocations(std::span<const Allocation> entries, std::size_t bytes) {
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto &a = entries[i];
        if ((a.offset & 3) || a.offset > bytes || a.words > (bytes - a.offset) / 4) return false;
        for (std::size_t j = 0; j < i; ++j) {
            const auto &b = entries[j];
            if (a.offset < b.offset + b.words * 4 && b.offset < a.offset + a.words * 4) return false;
        }
    }
    return true;
}
// ARM の B/BL。外部の行き先もケーブ内の行き先も名前で渡す。
constexpr std::uint32_t Branch(std::uintptr_t from, std::uintptr_t to, std::uint32_t opcode) {
    return opcode | (static_cast<std::uint32_t>((static_cast<std::int64_t>(to) -
                       static_cast<std::int64_t>(from) - 8) / 4) & 0xFFFFFFu);
}
std::array<std::uint32_t, kAllocations[0].words> Tree(std::uintptr_t base);
std::array<std::uint32_t, kAllocations[1].words> DigHoles(std::uintptr_t base);
std::array<std::uint32_t, kAllocations[2].words> DigScrape(std::uintptr_t base);
std::array<std::uint32_t, kAllocations[3].words> DigDirt(std::uintptr_t base);
// カメラの目標の適用を飛ばす: S0 = 1.0 にして、関数の先頭の PUSH {R4-R8,LR} と組の POP で戻る。
// 3DS の CPU（ARMv6K・VFPv2）には即値の VMOV が無いので、整数のレジスタを経て入れる。
std::array<std::uint32_t, kAllocations[4].words> CameraHold();
std::uintptr_t Address(std::size_t index);
} // namespace gohan::game::field_caves
