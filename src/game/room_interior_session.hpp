#pragma once
#include "game/room_layout.hpp"

// 内装の保存・読み込み・交換の進み方。ゲームの操作は Native、ファイルと確認は使う側（TakeAsk → Answer）に任せる。
// 部屋を変える前に今の内装を必ず SD へ退避し、途中で失敗したら元の内装へ戻す。
namespace gohan::game::room_interior {
using room_layout::Plan;
using room_layout::Snapshot;
enum class Kind { Save, Load, Swap };
// 使う側への頼み。Confirm は範囲の外の家具を削ってよいか。ほかは Before() を、保存枠か退避のファイルへ書く。
enum class Ask { None, Save, Confirm, Backup, Exchange };
enum class End {
    None, Saved, Loaded, Swapped, Cancelled,
    NotReady,     // 家具の操作の途中・自分の部屋でない
    Invalid,      // 保存した配置が正しくない
    SaveFailed, BackupFailed,
    RoomChanged,
    ChangeFailed, // 何も変えずに終わった
    Restored,     // 変えられず、元へ戻した
    RestoreFailed, RestoreInvalid,
};

// Native: Begin（場所を覚えて画面を止める）・Same（まだ同じ場所か）・End・Capture・CheckSurfaces・MakePlan・SameSize・
// RemoveAll・Furniture（数。ready なら全部の準備が済んでいる事も）・ResetChips・Spawn・Finish。
template <class Native> class Session {
  public:
    static constexpr unsigned PhaseLimit = 1800; // 1 つの段を待つ上限（60 秒）
    explicit Session(Native &native) : native_(native) {}
    bool Busy() const { return state_ != State::Idle; }
    // target は Load・Swap だけ。
    bool Start(Kind kind, const Snapshot *target) {
        if (Busy() || (kind != Kind::Save && !target)) return false;
        kind_ = kind;
        if (target) target_ = *target;
        changed_ = rollback_ = false;
        Enter(State::Prepare);
        return true;
    }
    const Snapshot &Before() const { return before_; }
    unsigned Clipped() const { return plan_.clipped; }
    Ask TakeAsk() { const auto a = ask_; ask_ = Ask::None; return a; }
    // 頼みの答え。待っていなければ捨てる。
    void Answer(bool ok) { if (waiting_ != Ask::None) reply_ = ok ? Reply::Yes : Reply::No; }
    // 毎フレーム。終わったフレームだけ None 以外を返す。
    End Step() {
        if (state_ == State::Idle) return End::None;
        if (state_ == State::Prepare) return StepPrepare();
        if (waiting_ == Ask::Save) { // もう画面は止めていない。部屋を出ていても書き終える
            if (reply_ == Reply::None) return End::None;
            return Stop(reply_ == Reply::Yes ? End::Saved : End::SaveFailed);
        }
        if (!native_.Same()) return Stop(End::RoomChanged);
        if (waiting_ != Ask::None) return StepReply();
        if (++frames_ > PhaseLimit) return Fail();
        unsigned count = 0;
        switch (state_) {
        case State::Remove:
            changed_ = true;
            if (!native_.RemoveAll()) return Fail();
            Enter(State::Empty);
            break;
        case State::Empty:
            if (!native_.Furniture(count, false)) return Fail();
            if (count) stable_ = 0;
            else if (++stable_ >= 3) { // 描き終わってから
                native_.ResetChips();
                Enter(State::Spawn);
            }
            break;
        case State::Spawn: // 1 フレームに 1 つ
            if (next_ == plan_.count) Enter(State::Settle);
            else if (!native_.Spawn(target_.records[plan_.order[next_++]])) return Fail();
            break;
        case State::Settle:
            if (!native_.Furniture(count, true) || count != plan_.count) { stable_ = 0; break; }
            if (++stable_ < 2) break;
            native_.Finish(target_);
            if (rollback_) return Stop(End::Restored);
            if (kind_ != Kind::Swap) return Stop(End::Loaded);
            Request(Ask::Exchange);
            break;
        default: break;
        }
        return End::None;
    }
    void Abort() { if (Busy()) Stop(End::None); }

  private:
    enum class State { Idle, Prepare, Wait, Remove, Empty, Spawn, Settle };
    enum class Reply { None, Yes, No };
    void Enter(State state) {
        state_ = state;
        frames_ = stable_ = next_ = 0;
    }
    void Request(Ask ask) {
        Enter(State::Wait);
        ask_ = waiting_ = ask;
        reply_ = Reply::None;
    }
    End Stop(End end) {
        native_.End();
        ask_ = waiting_ = Ask::None;
        state_ = State::Idle;
        return end;
    }
    End StepPrepare() {
        if (!native_.Begin() || !native_.Capture(before_)) return Stop(End::NotReady);
        if (kind_ == Kind::Save) {
            native_.End();
            Request(Ask::Save);
            return End::None;
        }
        if (!native_.CheckSurfaces(target_) || !native_.MakePlan(target_, plan_)) return Stop(End::Invalid);
        Request(native_.SameSize(target_) ? Ask::Backup : Ask::Confirm);
        return End::None;
    }
    End StepReply() {
        if (reply_ == Reply::None) return End::None;
        const auto ask = waiting_;
        const bool yes = reply_ == Reply::Yes;
        waiting_ = Ask::None;
        switch (ask) {
        case Ask::Confirm:
            if (!yes) return Stop(End::Cancelled);
            Request(Ask::Backup);
            return End::None;
        case Ask::Backup:
            if (!yes) return Stop(End::BackupFailed);
            Enter(State::Remove);
            return End::None;
        default: return yes ? Stop(End::Swapped) : Fail(); // Exchange
        }
    }
    End Fail() {
        if (!changed_) return Stop(End::ChangeFailed);
        if (rollback_) return Stop(End::RestoreFailed);
        rollback_ = true;
        target_ = before_;
        if (!native_.MakePlan(target_, plan_)) return Stop(End::RestoreInvalid);
        Enter(State::Remove);
        return End::None;
    }

    Native &native_;
    Snapshot target_{}, before_{};
    Plan plan_{};
    Kind kind_ = Kind::Save;
    State state_ = State::Idle;
    Ask ask_ = Ask::None, waiting_ = Ask::None;
    Reply reply_ = Reply::None;
    unsigned frames_ = 0, stable_ = 0, next_ = 0;
    bool changed_ = false, rollback_ = false;
};
} // namespace gohan::game::room_interior
