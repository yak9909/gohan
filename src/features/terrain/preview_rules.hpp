#pragma once
#include "game/terrain_live.hpp"

// 地形エディターで選んだ地形を、けっていする前に村で見せる。けっていせずに閉じたら、開いた時の地形へ戻す。ゲームに触れない。PC で試験する。
namespace gohan::features::terrain {
namespace land = game::terrain;
class Preview {
  public:
    // Blocked: この村の作りでは替えられない（1 回だけ知らせる）。Commit: 控えを取って、けっていした地形にする。Restored: 戻し終わった。
    enum class Event { None, Blocked, Commit, Restored };
    void Begin(const land::Map &now) { first_ = target_ = now; stage_ = Stage::Showing; dirty_ = told_ = false; }
    void Want(const land::Map &map) {
        if (stage_ != Stage::Showing || map == target_) return;
        target_ = map;
        dirty_ = true;
    }
    void Keep() { if (stage_ == Stage::Showing) stage_ = Stage::Keeping; }
    void Cancel() { if (stage_ != Stage::Idle) { target_ = first_; stage_ = Stage::Restoring; } }
    void Again() { dirty_ = true; } // 替えている途中で止まった
    bool Busy() const { return stage_ != Stage::Idle; }
    const land::Map &First() const { return first_; }
    const land::Map &Target() const { return target_; }
    // town: Free(手が空いていて、替えてよい時)・Read・Why・Fits(地図)・Apply(次)
    template <class Town> Event Step(Town &town) {
        land::Map now;
        if (stage_ == Stage::Idle || !town.Free() || !town.Read(now)) return Event::None;
        if (stage_ == Stage::Keeping) { stage_ = Stage::Idle; return Event::Commit; }
        if (stage_ == Stage::Restoring) {
            if (now == target_) { stage_ = Stage::Idle; return Event::Restored; }
            town.Apply(target_); // 断られたら、次のフレームにまた頼む
            return Event::None;
        }
        if (!dirty_) return Event::None;
        if (now == target_ || !town.Fits(target_)) { dirty_ = false; return Event::None; } // 入り切らない間は、入る選び方になるまで待つ
        const auto why = town.Why();
        if (why == land::Blocked::Cells || why == land::Blocked::Shadows) return Event::None; // 用意ができるのを待つ
        dirty_ = false;
        if (why == land::Blocked::None) {
            dirty_ = !town.Apply(target_);
            return Event::None;
        }
        if (told_) return Event::None;
        told_ = true;
        return Event::Blocked;
    }

  private:
    enum class Stage { Idle, Showing, Keeping, Restoring };
    Stage stage_ = Stage::Idle;
    land::Map first_{}, target_{};
    bool dirty_ = false, told_ = false;
};
} // namespace gohan::features::terrain
