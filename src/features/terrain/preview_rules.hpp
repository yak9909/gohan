#pragma once
#include "game/terrain_live.hpp"

// 地形エディターで選んだ地形を、けっていする前に村で見せる。けっていせずに閉じたら、開いた時の地形へ戻す。ゲームに触れない。PC で試験する。
namespace gohan::features::terrain {
namespace land = game::terrain;
class Preview {
  public:
    // Later: 部屋を読み直さないと替えられない区画が残っている。Commit: 控えを取って、けっていした地形にする。Restored: 戻し終わった。
    enum class Event { None, Later, Commit, Restored };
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
    // town: Free(手が空いていて、替えてよい時)・Read・Why(今, 次)・Fits(地図)・Live(次)・Reload(次)
    template <class Town> Event Step(Town &town) {
        land::Map now;
        if (stage_ == Stage::Idle || !town.Free() || !town.Read(now)) return Event::None;
        if (stage_ == Stage::Keeping) { stage_ = Stage::Idle; return Event::Commit; }
        if (stage_ == Stage::Restoring) {
            if (now == target_) { stage_ = Stage::Idle; return Event::Restored; }
            town.Reload(target_); // その場で替えられれば、読み直さない。断られたら、次のフレームにまた頼む
            return Event::None;
        }
        if (!dirty_) return Event::None;
        dirty_ = false;
        if (now == target_ || !town.Fits(target_)) return Event::None; // 入り切らない間は、入る選び方になるまで待つ
        bool later = false;
        auto next = now;
        for (unsigned i = 0; i < land::Cells; ++i) {
            if (now[i] == target_[i]) continue;
            auto trial = next;
            trial[i] = target_[i];
            const auto why = town.Why(now, trial);
            if (why == land::ReloadWhy::None) next = trial;
            else if (why == land::ReloadWhy::Cells || why == land::ReloadWhy::Shadows) dirty_ = true; // 用意ができるのを待つ
            else later = true;
        }
        // 途中の組み合わせは、入り切るとは限らない（小さくする区画だけが、後に残った時など）。
        if (next != now && town.Fits(next)) town.Live(next);
        if (!later || told_) return Event::None;
        told_ = true;
        return Event::Later;
    }

  private:
    enum class Stage { Idle, Showing, Keeping, Restoring };
    Stage stage_ = Stage::Idle;
    land::Map first_{}, target_{};
    bool dirty_ = false, told_ = false;
};
} // namespace gohan::features::terrain
