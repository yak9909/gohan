#pragma once
#include "core/feature.hpp"
#include "game/material_tint.hpp"
#include <array>
#include <span>
namespace gohan::world {
class UnitCursor {
  public:
    using Position = std::array<float, 3>; // 世界座標。高さ（[1]）が NaN ならその位置の地面
    class Ownership {
      public:
        bool Acquire(const void *owner) {
            if (!owner || (owner_ && owner_ != owner)) return false;
            owner_ = owner; return true;
        }
        bool Release(const void *owner) {
            if (!owner || owner_ != owner) return false;
            owner_ = nullptr; return true;
        }
        bool Is(const void *owner) const { return owner && owner_ == owner; }
        const void *Get() const { return owner_; }
      private:
        const void *owner_ = nullptr;
    };
    static bool Acquire(const void *owner);
    static bool Release(const void *owner);
    // over_ground: マイデザインより上・ほかの村の物体より下に描く（エディターだけ。マイデザインを先に描かせる）。
    // dims: 位置ごとの薄さ（0 = 普通、1〜3 = 薄い。濃さは 90・120・60）。空なら全部普通（今までと同じ描き方）。
    // 薄く描けない時（材質の段 4 が素通しでない等）は普通に描く。
    static bool Desired(const void *owner, bool shown, std::span<const Position>,
                        game::material::Colour colour = {}, bool over_ground = false, std::span<const std::uint8_t> dims = {});
    // 大きさ（1 = マス 1 つ分）と、縞を 45 度にするか。向きを替えると組み直す。持ち主が替わると元（1・45 度）へ戻る。
    static bool Shape(const void *owner, float scale, bool diagonal);
    // 印（単色の板）: カーソルより先に描く。空なら描かない。作れなかった理由は Status().mark_failure。
    static bool Marks(const void *owner, std::span<const Position>, std::uint32_t rgb, std::uint8_t alpha);
    static bool Busy(const void *owner);
    static const core::Feature &Feature();
    struct Report {
        unsigned stage = 0, failure = 0, positions = 0, drawn = 0;
        unsigned mark_failure = 0; // 印を描けなかった理由（0 = 無し、101 = 材質が取れない、102 = フラグメントの設定が体の物でない）
        std::uint64_t load_polls = 0;
        std::uint32_t parent_bytes = 0;
        bool retained_on_shutdown = false;
    };
    static Report Status();
};
}
