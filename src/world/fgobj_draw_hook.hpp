#pragma once
#include "core/feature.hpp"
#include <cstdint>
namespace gohan::world {
class FgobjDrawHook {
  public:
    // OverGround: 層 0 の前。登録があるフレームだけ、先にマイデザインを描いてから配る
    //   （地面 → マイデザイン → OverGround → Before → 層 0 → After）。登録が無いフレームは並べ替えない。
    enum class Where { Before, After, BeforeLayer1, OverGround };
    using Draw = void (*)(std::uintptr_t, void *);
    // ゲームのフレーム処理から使う。外した後は userdata を返してよい。
    static bool Add(const void *owner, Where, Draw, void *userdata);
    static void Remove(const void *owner);
    // 物体ごとの色付け（持ち主は 1 つ）。kinds はマスごとの種類（0 = 無し、1〜3 = colours の番号 + 1、112 × 96）。
    // 外すまで kinds を生かしておくこと。ほかの改造が描画関数の表を書き換えていれば false。
    struct Colour { std::uint32_t rgb; std::uint8_t strength; };
    static bool Tint(const void *owner, const std::uint8_t *kinds, const Colour (&colours)[3]);
    static void ClearTint(const void *owner);
    static bool Available();
    static const core::Feature &Feature();
};
}
