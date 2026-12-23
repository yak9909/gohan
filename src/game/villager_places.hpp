#pragma once
#include "game/villager_plan.hpp"

// 受け持つ物を、ほかの住民との兼ね合いで決める時の返事。
namespace gohan::game::villager { enum class Next { Waiting, Found, None }; }

// 木や掘る物のうち、どれの、どちら側に立つかを決める。実際に歩く道のりが一番短い所を選ぶ。
namespace gohan::game::villager {
class Places {
  public:
    enum class Result { Busy, Found, None };
    static constexpr unsigned Max = 8;
    Cell targets[Max]{};
    unsigned count = 0;

    Cell Target() const { return targets[target_]; }
    Cell Stand() const { return stand_; }
    bool Chosen() const { return chosen_; }
    // 並べ直した時や、別の物へ移る時に、選び直しを始める。
    void Restart() { *this = {}; }
    void Only(Cell target) { *this = {}; targets[0] = target; count = 1; }
    // in_order: 近さの基準が住民でない時。targets の順を守り、立つ側だけを道のりで選ぶ。
    template <class Good, class CanStand> Result Step(const WalkPort &walk, bool in_order, Good good, CanStand can_stand) {
        chosen_ = false;
        const Cell here = walk.here();
        while (walk.finder && !straight_) {
            const unsigned first = in_order ? group_ : 0, last = in_order ? group_ + 1 : count;
            if (first >= count) { straight_ = true; break; }
            // 基準に一番近い物が遠い時に、手の届く後の物を先に選ばない。
            bool reach = false;
            for (unsigned t = first; t < last; ++t) reach = reach || Finder::InReach(here, targets[t]);
            if (!reach) {
                if (!in_order) { straight_ = true; break; }
                if (Straight(here, first, last, good, can_stand)) return Take();
                ++group_;
                continue;
            }
            const auto found = walk.finder->Step(this, here, walk.open, [&](Cell cell) { return Pick(cell, first, last, good, can_stand); });
            if (found == Finder::Result::Busy) return Result::Busy;
            if (found == Finder::Result::Found) return Take();
            if (!in_order) straight_ = true; else ++group_;
        }
        // 歩ける範囲の外。まっすぐ測って近い側から試し、道はゲームに任せる。
        return Straight(here, 0, count, good, can_stand) ? Take() : Result::None;
    }

  private:
    static constexpr Cell sides[4] = {{0, 1}, {-1, 0}, {1, 0}, {0, -1}};
    template <class Good, class CanStand> bool Straight(Cell here, unsigned first, unsigned last, Good &good, CanStand &can_stand) {
        for (unsigned t = first; t < last; ++t) {
            int best = -1, best_distance = 0;
            for (int s = 0; s < 4; ++s) {
                const Cell cell{targets[t].x + sides[s].x, targets[t].y + sides[s].y};
                if (tried_[t] >> s & 1 || !good(targets[t]) || !can_stand(cell, targets[t])) continue;
                const int distance = Distance(cell, here);
                if (best < 0 || distance < best_distance) { best = s; best_distance = distance; }
            }
            if (best < 0) continue;
            pick_ = t; side_ = unsigned(best);
            return true;
        }
        return false;
    }
    template <class Good, class CanStand> bool Pick(Cell cell, unsigned first, unsigned last, Good &good, CanStand &can_stand) {
        for (unsigned t = first; t < last; ++t) for (unsigned s = 0; s < 4; ++s) {
            if (!(Cell{targets[t].x + sides[s].x, targets[t].y + sides[s].y} == cell) || tried_[t] >> s & 1) continue;
            if (!good(targets[t]) || !can_stand(cell, targets[t])) continue;
            pick_ = t; side_ = s;
            return true;
        }
        return false;
    }
    Result Take() {
        target_ = pick_;
        tried_[target_] |= std::uint8_t(1u << side_);
        stand_ = {targets[target_].x + sides[side_].x, targets[target_].y + sides[side_].y};
        chosen_ = true;
        return Result::Found;
    }
    Cell stand_;
    unsigned target_ = 0, pick_ = 0, side_ = 0, group_ = 0;
    std::uint8_t tried_[Max]{};
    bool straight_ = false, chosen_ = false;
};
} // namespace gohan::game::villager
