#pragma once
#include "game/villager_places.hpp"

// 住民 1 人に、スコップへ持ち替え、近くの掘れる物まで歩き、掘り起こさせる手順。埋まっていた品は、見せてからしまう。
// ゲームの呼び出しは差し替えられるので PC で試験する。
namespace gohan::game::villager {
enum class Dug { Missed, Gone, Found }; // 掘れなかった / 掘り起こした / 埋まっていた品を掘り出した
struct DigPort {
    const WalkPort &walk;
    unsigned (*targets)(Cell *out, unsigned max); // 近い順
    bool (*diggable)(Cell cell);
    bool (*buried)(Cell cell);                    // 埋まっている品か（掘る動きが違う）
    bool (*can_stand)(Cell stand, Cell cell);
    void (*hold)(bool scoop); // スコップへ持ち替える / 元の物へ戻す
    bool (*held)();
    void (*face)(Cell cell);
    bool (*faced)();
    void (*swing)();              // 振りかぶる
    void (*dig)(bool buried);     // 掘る
    void (*effects)(Cell cell, bool buried); // 掘る動きの間、毎フレーム（土と音）
    bool (*played)();             // 頼んだアニメが済んだ
    bool (*impact)(bool buried);  // 掘れるコマを過ぎた
    bool (*lifted)();             // 品がスコップの先から手へ移るコマを過ぎた
    Dug (*dig_up)(Cell cell);
    void (*carry)();              // 掘り出した品をスコップの先に出す。毎フレーム
    void (*show)();               // 掘り出した品を手に出す。毎フレーム
    void (*stow)();               // 品をしまう
    void (*stowing)(unsigned frame); // しまう間、毎フレーム
    Next (*next)(Cell &target) = nullptr; // 受け持つ物を決めてもらう。無ければ、上の一覧から自分で選ぶ
    void (*give_up)(Cell target) = nullptr; // その物へは行けなかった
    bool (*in_order)() = nullptr; // targets の順を守る
};
class Dig {
  public:
    enum class State { Idle, Equip, Choose, Walk, Face, Swing, Dig, Show, Stow, Rest, PutAway, Done, NoTarget, NoPath, Failed };
    static constexpr unsigned ShowFrames = 90, WaitLimit = 300; // 見せるのは 3 秒
    static constexpr unsigned ChooseLimit = 1800; // 道探しは、ほかの住民の番も待つ
    static constexpr unsigned RestFrames = 30; // 済んだ後、スコップを持ったまま立っている間

    void Begin() { *this = {}; state_ = State::Equip; }
    void Cancel() { *this = {}; }
    const Walk &Walking() const { return walk_; }
    State Get() const { return state_; }
    bool Busy() const { return state_ != State::Idle && state_ < State::Done; }
    // ほかの住民に使わせないマス（掘る所と、立つ所）。
    bool Claims(Cell cell) const {
        return Busy() && state_ < State::Show && places_.Chosen() && (cell == Target() || cell == places_.Stand());
    }

    // 住民の更新の中で毎フレーム 1 回。
    State Step(const DigPort &port) {
        if (!Busy()) return state_;
        ++wait_;
        switch (state_) {
        case State::Equip:
            if (!asked_) {
                places_.count = port.targets(places_.targets, Places::Max);
                if (!places_.count) return state_ = State::NoTarget; // まだ持ち替えていない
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
            auto found = places_.Step(port.walk, given_ || (port.in_order && port.in_order()), port.diggable, port.can_stand);
            if (given_ && found == Places::Result::None) { // となりへ行けない。別の物にしてもらう
                port.give_up(places_.targets[0]);
                given_ = false;
                break;
            }
            if (found == Places::Result::None) Finish(port, State::NoPath);
            else if (found == Places::Result::Found) { walk_.Begin(places_.Stand()); Go(State::Walk); }
            else if (wait_ > ChooseLimit) Finish(port, State::Failed);
            break;
        }
        case State::Walk: // 長さの上限は Walk の側にある
            walk_.Step(port.walk);
            if (walk_.Busy()) break;
            if (walk_.Get() != Walk::State::Arrived || !port.diggable(Target())) { Go(State::Choose); break; }
            port.face(Target());
            Go(State::Face);
            break;
        case State::Face:
            if (port.faced()) { port.swing(); Go(State::Swing); }
            else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        case State::Swing:
            if (port.played()) { buried_ = port.buried(Target()); port.dig(buried_); Go(State::Dig); }
            else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        case State::Dig: {
            const bool over = port.played();
            port.effects(Target(), buried_);
            if (!struck_ && (over || port.impact(buried_))) { // コマを見逃しても、必ず 1 回だけ掘る
                struck_ = true;
                dug_ = port.dig_up(Target());
            }
            if (dug_ == Dug::Found) {
                lifted_ = lifted_ || over || port.lifted();
                if (lifted_) port.show(); else port.carry();
            }
            if (over) {
                if (dug_ == Dug::Found) Go(State::Show);
                else if (dug_ == Dug::Gone) Go(State::Rest);
                else Finish(port, State::Failed);
            } else if (wait_ > WaitLimit) Finish(port, State::Failed);
            break;
        }
        case State::Show:
            if (wait_ < ShowFrames) port.show();
            else { port.stow(); Go(State::Stow); }
            break;
        case State::Stow:
            if (port.played() || wait_ > WaitLimit) Go(State::Rest);
            else port.stowing(wait_);
            break;
        case State::Rest:
            if (wait_ >= RestFrames) Finish(port, State::Done);
            break;
        case State::PutAway:
            if (port.held() || wait_ > WaitLimit) state_ = result_;
            break;
        default: break;
        }
        return state_;
    }

  private:
    State NoneLeft() const { return State::NoPath; }
    Cell Target() const { return places_.Target(); }
    void Go(State state) { state_ = state; wait_ = 0; }
    void Finish(const DigPort &port, State result) {
        port.hold(false);
        result_ = result;
        Go(State::PutAway);
    }
    State state_ = State::Idle, result_ = State::Idle;
    Walk walk_;
    Places places_;
    unsigned wait_ = 0;
    bool asked_ = false, struck_ = false, buried_ = false, lifted_ = false, given_ = false;
    Dug dug_ = Dug::Missed;
};
} // namespace gohan::game::villager
