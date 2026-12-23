#pragma once
#include "game/villager_nurture.hpp"

// 住民 1 人に、決めたマスか一番近い空きマスのとなりまで歩かせ、品を置かせる手順。ゲームの呼び出しは差し替えられるので PC で試験する。
namespace gohan::game::villager {
struct DropPort {
    const WalkPort &walk;
    bool (*free)(Cell cell);                  // 置けるマスで、ほかの住民が使っていない
    bool (*can_stand)(Cell stand, Cell cell); // そこに立てて、マスに手が届く
    void (*face)(Cell cell);
    bool (*faced)();
    void (*put)();           // 置く動きを始める
    bool (*played)();        // 置いた後の待ちまで済んだ
    bool (*impact)();        // 置く時になった
    Answer (*ask)(Cell cell); // 置くと頼む。Accepted = 頼めた、Waiting = 今は頼めないので次のフレームに
    Answer (*answer)();      // 頼んだ返事
    const NurturePort &nurture;
    bool (*grows)();          // 種や苗から育てて見せる物か
    bool (*later)();          // 最初の段階より後まで育てる
    bool (*can_throw)(Cell stand) = nullptr; // 離れた所から投げ入れる時に、そこに立てるか
};
class Drop {
  public:
    enum class State { Idle, Choose, Walk, Face, Put, Nurture, Placed, NoPlace, Failed };
    static constexpr int Rings = 4, ThrowRings = 6;
    static constexpr unsigned TryLimit = 12, WaitLimit = 300;

    // exact: 言われたマスだけに置く。ふさがっていても、近くへ替えない。となりに立てなければ、離れた所から投げ入れる。
    void Begin(Cell want, bool exact = false) { *this = {}; want_ = want; rings_ = exact ? 0 : Rings; state_ = State::Choose; }
    bool Untouched() const { return state_ < State::Face; } // まだマスに何もしていない
    void Cancel() { *this = {}; }
    const Walk &Walking() const { return walk_; }
    State Get() const { return state_; }
    bool Busy() const { return state_ != State::Idle && state_ < State::Placed; }
    Cell Target() const { return cell_; }
    bool Pouring() const { return state_ == State::Nurture && nurture_.Pouring(); }
    // ほかの住民に使わせないマス。
    bool Claims(Cell cell) const { return Busy() && state_ != State::Choose && (cell == cell_ || cell == stand_); }

    // 住民の更新の中で毎フレーム 1 回。
    State Step(const DropPort &port) {
        if (!Busy()) return state_;
        ++wait_;
        switch (state_) {
        case State::Choose: Choose(port); break;
        case State::Walk: // 長さの上限は Walk の側にある
            walk_.Step(port.walk);
            if (walk_.Busy()) break;
            if (walk_.Get() != Walk::State::Arrived) { Go(State::Choose); break; }
            if (!port.free(cell_)) { NextCell(); break; } // 歩いている間にふさがった
            if (port.grows()) { nurture_.Begin(cell_, port.later()); Go(State::Nurture); break; }
            port.face(cell_);
            Go(State::Face);
            break;
        case State::Face:
            if (port.faced()) { port.put(); asked_ = accepted_ = false; Go(State::Put); }
            else if (wait_ > WaitLimit) Go(State::Failed);
            break;
        case State::Put: {
            const bool over = port.played();
            if (!asked_ && (over || port.impact())) { // コマを見逃しても、終わりには頼む
                const auto asked = port.free(cell_) ? port.ask(cell_) : Answer::Refused;
                if (asked == Answer::Refused) { NextCell(); break; }
                asked_ = asked == Answer::Accepted;
            }
            if (asked_ && !accepted_) {
                const auto answer = port.answer();
                if (answer == Answer::Refused) { NextCell(); break; } // ほかの人が先に置いた
                accepted_ = answer == Answer::Accepted;
            }
            if (accepted_ && over) Go(State::Placed);
            else if (wait_ > WaitLimit) Go(accepted_ ? State::Placed : State::Failed);
            break;
        }
        case State::Nurture: // 長さの上限は Nurture の側にある
            nurture_.Step(port.nurture);
            if (nurture_.Busy()) break;
            if (nurture_.Get() == game::villager::Nurture::State::NoHole) NextCell(); // まだ何も変えていない
            else Go(nurture_.Get() == game::villager::Nurture::State::Done ? State::Placed : State::Failed);
            break;
        default: break;
        }
        return state_;
    }

  private:
    void Go(State state) { state_ = state; wait_ = 0; }
    void NextCell() { ++index_; sides_ = 0; Go(State::Choose); }
    // 近いマスから順に、となりに立てる所を探す。となりは、今いる所に近い方から。
    void Choose(const DropPort &port) {
        constexpr Cell offsets[] = {{0, 1}, {-1, 0}, {1, 0}, {0, -1}};
        if (++tries_ > TryLimit) return Go(State::NoPlace);
        for (; index_ < CellsWithin(rings_); ++index_, sides_ = 0) {
            const Cell cell = Nearby(want_, index_);
            if (!port.free(cell)) continue;
            int best = -1, best_distance = 0;
            const Cell here = port.walk.here();
            for (int side = 0; side < 4; ++side) {
                const Cell stand{cell.x + offsets[side].x, cell.y + offsets[side].y};
                if (sides_ >> side & 1 || !port.can_stand(stand, cell)) continue;
                const int distance = Distance(stand, here);
                if (best < 0 || distance < best_distance) { best = side; best_distance = distance; }
            }
            if (best < 0) continue;
            sides_ |= 1u << best;
            cell_ = cell;
            stand_ = {cell.x + offsets[best].x, cell.y + offsets[best].y};
            walk_.Begin(stand_);
            return Go(State::Walk);
        }
        if (!rings_ && port.can_throw && !port.grows() && port.free(want_)) while (++throw_ < CellsWithin(ThrowRings)) {
            const Cell stand = Nearby(want_, throw_);
            if (Steps(stand, want_) == 1 || !port.can_throw(stand)) continue; // となりは、上で試した
            index_ = 0;
            cell_ = want_;
            stand_ = stand;
            walk_.Begin(stand_);
            return Go(State::Walk);
        }
        Go(State::NoPlace);
    }
    State state_ = State::Idle;
    Walk walk_;
    game::villager::Nurture nurture_;
    Cell want_, cell_, stand_;
    int index_ = 0, rings_ = Rings, throw_ = 0;
    unsigned sides_ = 0, tries_ = 0, wait_ = 0;
    bool asked_ = false, accepted_ = false;
};
} // namespace gohan::game::villager
