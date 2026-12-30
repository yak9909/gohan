#pragma once
#include "game/patch_set.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::unlock_catalog {
// 本人・村・場面を確認画面の前後で照合する。空値なら変更不可。
struct Owner {
    std::uintptr_t garden = 0, save = 0, scene = 0, actor = 0, net = 0;
    std::uint16_t player_id = 0, town_id = 0;
    unsigned slot = 4;
    explicit operator bool() const { return garden && save && scene && actor && net && player_id && town_id && slot < 4; }
    bool operator==(const Owner &) const = default;
};
struct Range { unsigned first, last; };
// カタログ15分類。記憶するのは購入/入手登録だけで、図鑑・オーディオ登録とは別。
inline constexpr Range Ranges[] = {
    {0x234C, 0x23EA}, {0x23EB, 0x2492}, {0x29DF, 0x30CB}, {0x2495, 0x2681},
    {0x2682, 0x26EC}, {0x26F8, 0x2776}, {0x2777, 0x279E}, {0x279F, 0x27E5},
    {0x280B, 0x28F4}, {0x28F5, 0x292E}, {0x27E6, 0x280A}, {0x223F, 0x2281},
    {0x212B, 0x2185}, {0x295C, 0x29DE}, {0x3130, 0x3172},
};
inline constexpr unsigned WordCount = 0xBA;
using Words = std::array<std::uint32_t, WordCount>;
inline constexpr Words Masks = [] {
    Words masks{};
    for (auto range : Ranges) for (unsigned id = range.first; id <= range.last; ++id) {
        const auto bit = id - 0x2000;
        masks[bit / 32] |= std::uint32_t(1) << (bit % 32);
    }
    return masks;
}();
inline constexpr unsigned CatalogCount = [] {
    unsigned count = 0;
    for (auto r : Ranges) count += r.last - r.first + 1;
    return count;
}();
static_assert(CatalogCount == 3623);
bool Wire();
void Shutdown();
Owner Capture();
Result Unlock(const Owner &selected);

// 書く前に全対象を読めることを確かめ、確認の本人が同じ場合に限り対象語だけを更新。
// 読み返しに失敗した時は、同じ本人である場合だけ書いた分を元へ戻す。
template<class Access> Result UnlockWith(const Owner &selected, const Access &access) {
    if (!selected || access.capture() != selected) return Result::NotReady;
    Words before{};
    for (unsigned i = 0; i < WordCount; ++i) {
        if (Masks[i] && !access.read(selected, i, before[i])) return Result::NotReady;
    }
    if (access.capture() != selected) return Result::NotReady;
    unsigned done = 0;
    for (; done < WordCount; ++done) {
        if (!Masks[done] || (before[done] & Masks[done]) == Masks[done]) continue;
        if (!access.write(selected, done, before[done] | Masks[done])) break;
    }
    bool good = done == WordCount && access.capture() == selected;
    for (unsigned i = 0; good && i < WordCount; ++i) {
        if (!Masks[i]) continue;
        std::uint32_t after = 0;
        good = access.read(selected, i, after) && after == (before[i] | Masks[i]);
    }
    if (good) return Result::Ok;
    // 書き損じの語も含め、元の値を読めていた範囲で復帰する。
    if (access.capture() == selected) {
        if (done < WordCount) ++done;
        for (unsigned i = 0; i < done; ++i) {
            if (Masks[i] && (before[i] & Masks[i]) != Masks[i])
                access.write(selected, i, before[i]);
        }
    }
    return Result::Failed;
}
} // namespace gohan::game::unlock_catalog
