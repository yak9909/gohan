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
    static bool Available();
    static const core::Feature &Feature();
};
}
