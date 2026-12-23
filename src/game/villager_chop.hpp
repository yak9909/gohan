#pragma once
#include "game/villager_places.hpp"

// 住民 1 人に、オノへ持ち替え、近くの木まで歩き、切り倒すまで打たせる手順。ゲームの呼び出しは差し替えられるので PC で試験する。
namespace gohan::game::villager {
enum class Strike { Missed, Hit, Felled }; // 打てなかった / 打った / 倒れた
struct ChopPort {
    const WalkPort &walk;
    unsigned (*trees)(Cell *out, unsigned max); // 近い順
    bool (*choppable)(Cell tree);               // まだ切れる木か
    bool (*can_stand)(Cell stand, Cell tree);   // そこに立てて、木に届くか
    void (*hold)(bool axe);                     // オノへ持ち替える / 元の物へ戻す
    bool (*held)();                             // 持ち替えが済んだ
    void (*face)(Cell tree);
    bool (*faced)();
    void (*swing)(); // 振りかぶって振り下ろす
    void (*hit)();   // 当たって戻る
    bool (*played)(); // 頼んだアニメが済んだ
    bool (*impact)(); // hit のアニメの、当たるコマを過ぎた
    Strike (*strike)(Cell tree);
    Next (*next)(Cell &target) = nullptr; // 受け持つ物を決めてもらう。無ければ、上の一覧から自分で選ぶ
    void (*give_up)(Cell target) = nullptr; // その物へは行けなかった
    bool (*in_order)() = nullptr; // trees の順を守る
};
class Chop {
  public:
    enum class State { Idle, Equip, Choose, Walk, Face, Swing, Hit, Rest, PutAway, Felled, NoTree, NoPath, Failed, Stopped };
    static constexpr unsigned SwingLimit = 12, WaitLimit = 300;
    static constexpr unsigned ChooseLimit = 1800; // 道探しは、ほかの住民の番も待つ
    static constexpr unsigned RestFrames = 30;

    // repeat: 倒した後も持ち替えずに、近くに切れる木がある間は続ける。
    void Begin(bool repeat = false) { *this = {}; repeat_ = repeat; state_ = State::Equip; }
    void EndRepeat() { repeat_ = false; } // 今の木で終わる
    void Stop() { stop_ = true; }         // すぐやめて、元の物へ持ち替える
    void Cancel() { *this = {}; }
    const Walk &Walking() const { return walk_; }
    State Get() const { return state_; }
    bool Busy() const { return state_ != State::Idle && state_ < State::Felled; }
    unsigned Count() const { return felled_count_; } // 倒した本数
    // ほかの住民に使わせないマス（切っている木と、立つ所）。
    bool Claims(Cell cell) const {
        return Busy() && state_ != State::PutAway && places_.Chosen() && (cell == Tree() || cell == places_.Stand());
    }

    // 住民の更新の中で毎フレーム 1 回。
    State Step(const ChopPort &port) {
        if (!Busy()) return state_;
        if (stop_ && state_ != State::PutAway) {
            if (!asked_) return state_ = State::Stopped; // まだ持ち替えていない
            Finish(port, State::Stopped);
            return state_;
        }
        ++wait_;
        switch (state_) {
        case State::Equip:
            if (!asked_) {
                places_.count = port.trees(places_.targets, Places::Max);
                if (!places_.count) return state_ = State::NoTree; // まだ持ち替えていない
                port.hold(true);
                asked_ = true;
            } else if (port.held()) Go(State::Choose);
            else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        case State::Choose: {
            if (port.next && !given_) { // 物は、ほかの住民と合わせて決めてもらう。ここでは、立つ側だけを選ぶ
                Cell target;
                const auto next = port.next(target);
                if (next == Next::Found) { places_.Only(target); given_ = true; }
                else if (next == Next::None) { Finish(port, NoneLeft()); break; }
                else { if (wait_ > ChooseLimit) Finish(port, State::Failed); break; }
            }
            auto found = places_.Step(port.walk, given_ || (port.in_order && port.in_order()), port.choppable, port.can_stand);
            if (given_ && found == Places::Result::None) { // となりへ行けない。別の物にしてもらう
                port.give_up(places_.targets[0]);
                given_ = false;
                break;
            }
            if (found == Places::Result::None) Finish(port, felled_count_ ? State::Felled : State::NoPath);
            else if (found == Places::Result::Found) { walk_.Begin(places_.Stand()); Go(State::Walk); }
            else if (wait_ > ChooseLimit) Finish(port, State::Failed);
            break;
        }
        case State::Walk: // 長さの上限は Walk の側にある
            walk_.Step(port.walk);
            if (walk_.Busy()) break;
            if (walk_.Get() != Walk::State::Arrived) Go(State::Choose);
            else { port.face(Tree()); Go(State::Face); }
            break;
        case State::Face:
            if (port.faced()) Swing(port);
            else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        case State::Swing:
            if (port.played()) { port.hit(); struck_ = false; Go(State::Hit); }
            else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        case State::Hit: {
            const bool over = port.played();
            if (!struck_ && (over || port.impact())) { // コマを見逃しても、1 振りで必ず 1 回だけ打つ
                struck_ = true;
                felled_ = port.strike(Tree()) == Strike::Felled;
            }
            if (over) { if (felled_) Go(State::Rest); else Swing(port); }
            else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        }
        case State::Rest: // 倒れるのを、オノを持ったまま見ている
            if (wait_ >= RestFrames) Felled(port);
            break;
        case State::PutAway:
            if (port.held() || wait_ > WaitLimit) state_ = result_;
            break;
        default: break;
        }
        return state_;
    }

  private:
    State NoneLeft() const { return felled_count_ ? State::Felled : State::NoPath; }
    Cell Tree() const { return places_.Target(); }
    void Go(State state) { state_ = state; wait_ = 0; }
    void Felled(const ChopPort &port) {
        ++felled_count_;
        if (repeat_) {
            places_.Restart();
            given_ = false;
            swings_ = 0;
            felled_ = false;
            places_.count = port.trees(places_.targets, Places::Max);
            if (places_.count) return Go(State::Choose);
        }
        Finish(port, State::Felled);
    }
    void Swing(const ChopPort &port) {
        if (++swings_ > SwingLimit || !port.choppable(Tree())) return Finish(port, State::Failed);
        port.swing();
        Go(State::Swing);
    }
    void Finish(const ChopPort &port, State result) {
        port.hold(false);
        result_ = result;
        Go(State::PutAway);
    }
    State state_ = State::Idle, result_ = State::Idle;
    Walk walk_;
    Places places_;
    unsigned swings_ = 0, wait_ = 0, felled_count_ = 0;
    bool repeat_ = false, stop_ = false, asked_ = false, struck_ = false, felled_ = false, given_ = false;
};
} // namespace gohan::game::villager
