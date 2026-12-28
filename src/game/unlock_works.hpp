#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

namespace gohan::game::unlock_works {
// 解放欄は32ビット3語。3語目の上位15ビットは解放判定の対象外。
struct Flags { std::uint32_t words[3]; };
static_assert(sizeof(Flags) == 12);
inline constexpr unsigned FlagCount = 81;
inline constexpr std::uint32_t Masks[] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0x0001FFFFu};
struct View { Flags *flags = nullptr; bool safe = false; };
inline bool Unlocked(const Flags &field, unsigned index) {
    return index < FlagCount && (field.words[index / 32] & (1u << (index % 32)));
}
// 建設一覧や進行中の値を触らず、現在の解放ビットだけを立てる。2回目は同じ結果。
inline Result Apply(const View &view) {
    if (!view.safe || !view.flags) return Result::NotReady;
    for (unsigned i = 0; i < 3; ++i) {
        const auto value = view.flags->words[i];
        if ((value & Masks[i]) != Masks[i]) view.flags->words[i] = value | Masks[i];
    }
    return Result::Ok;
}
bool Wire();
void Shutdown();
Result UnlockAll();
} // namespace gohan::game::unlock_works
