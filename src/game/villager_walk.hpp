#pragma once

// 住民を 1 人、決めたマスまで歩かせる手順。ゲームの呼び出しは差し替えられるので PC で試験する。
namespace gohan::game::villager {
struct Cell {
    int x = 0, y = 0;
    bool operator==(const Cell &) const = default;
};
struct WalkPort {
    bool (*moving)();      // 立ち止まる以外の動作をしている
    void (*stop)();        // 立ち止まらせる
    bool (*step_done)();   // 今の動作が済んだ（1 マス歩き終えた）
    void (*keep_going)();  // 止まらずに次のマスへ続けさせる
    bool (*path_busy)();   // 経路の計算は全員で 1 フレームに 1 件。ほかの住民が使った
    bool (*path)(Cell to); // 経路を引く。引けなければ false
    Cell (*here)();
    bool (*next)(Cell &to); // 経路の次のマスを取り出す。無ければ false
    bool (*go)(Cell to);    // 1 マス歩かせる。入れないマスなら false
};
class Walk {
  public:
    enum class State { Idle, Stopping, Path, Walking, Arrived, NoPath, Stuck };
    static constexpr unsigned RetryLimit = 20, RetryWait = 30, FrameLimit = 5400;

    void Begin(Cell to) { *this = {}; to_ = to; state_ = State::Stopping; }
    void Cancel() { *this = {}; }
    State Get() const { return state_; }
    bool Busy() const { return state_ == State::Stopping || state_ == State::Path || state_ == State::Walking; }
    Cell Target() const { return to_; }

    // 住民の更新の中で毎フレーム 1 回。
    State Step(const WalkPort &port) {
        if (!Busy()) return state_;
        if (++frames_ > FrameLimit) return Finish(port, State::Stuck);
        if (state_ == State::Stopping) {
            if (port.moving()) port.stop();
            else if (port.step_done()) state_ = State::Path;
            return state_;
        }
        if (state_ == State::Path) {
            if (wait_) { --wait_; return state_; }
            if (port.here() == to_) return Finish(port, State::Arrived);
            if (port.path_busy()) return state_; // 順番待ち。道が無いのとは分ける
            if (!port.path(to_)) return Finish(port, State::NoPath);
            state_ = State::Walking;
        }
        if (!port.step_done()) {
            // 続ける印がある間は減速しない。最後のマスへ向かう間は立てず、ゲームに速さを落として立ち止まらせる。
            if (heading_ != to_) port.keep_going();
            return state_;
        }
        if (port.here() == to_) return Finish(port, State::Arrived); // 先に見る。経路の終わりは「次が無い」と区別できない
        Cell to;
        if (port.next(to) && port.go(to)) {
            heading_ = to;
            return state_;
        }
        // 途中で道がふさがった。立ち止まって引き直す。
        if (++retries_ > RetryLimit) return Finish(port, State::Stuck);
        port.stop();
        wait_ = RetryWait;
        return state_ = State::Path;
    }

  private:
    State Finish(const WalkPort &port, State state) {
        port.stop();
        return state_ = state;
    }
    State state_ = State::Idle;
    Cell to_, heading_{-1, -1}; // heading_ は今向かっているマス
    unsigned frames_ = 0, retries_ = 0, wait_ = 0;
};
} // namespace gohan::game::villager
