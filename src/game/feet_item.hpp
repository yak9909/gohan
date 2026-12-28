#pragma once
#include <cstdint>

namespace gohan::game::feet_item {
// 現在の場面の自分の足元（床の層）を読む。空のマスも読み取れる。
// 読めない場面では false（value は変更しない）。ゲームのスレッドから呼ぶ。
bool Read(std::uint32_t &value);
constexpr std::uint16_t Id(std::uint32_t value) { return std::uint16_t(value & 0x7FFFu); }
constexpr std::uint16_t Flags(std::uint32_t value) { return std::uint16_t(value >> 16); }
constexpr bool Buried(std::uint32_t value) { return (value & 0x80000000u) != 0; }
constexpr bool HasItem(std::uint32_t value) { return Id(value) != 0x7FFE && Id(value) != 0x7FFF; }
} // namespace gohan::game::feet_item
