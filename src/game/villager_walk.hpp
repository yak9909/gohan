#pragma once
#include "game/villager_finder.hpp"
#include <cstdint>

// 住民を 1 人、決めたマスまで歩かせる手順。ゲームの呼び出しは差し替えられるので PC で試験する。
// ゲームの長い経路は地形しか見ないので、人を避ける短い回り道と、押し合いになった時の譲り方はここで決める。
namespace gohan::game::villager {
struct WalkPort {
    bool (*moving)();      // 立ち止まる以外の動作をしている
    void (*stop)();        // 立ち止まらせる
    bool (*step_done)();   // 今の動作が済んだ（1 マス歩き終えた）
    void (*keep_going)();  // 止まらずに次のマスへ続けさせる
    bool (*path_busy)();   // 長い経路の計算は全員で 1 フレームに 1 件。ほかの住民が使った
    bool (*path)(Cell to); // 長い経路を引く。引けなければ false
    Cell (*here)();
    bool (*next)(Cell &to);    // 長い経路の次のマスを取り出す。無ければ false
    void (*go)(Cell to);       // となりのマスへ歩かせる
    bool (*open)(Cell cell);   // 地形と物の上で、立てるマス
    bool (*taken)(Cell cell);  // 今、プレイヤーかほかの住民がふさいでいる
    bool (*wanted)(Cell cell); // ほかの住民がこれから通る
    float (*distance)(Cell cell); // 今の位置からマスの中心まで
    unsigned (*patience)();    // 進めない時に待つフレーム数。住民ごとに変え、向かい合った 2 人が同じ動きをくり返さないようにする
    Finder *finder = nullptr;  // 広い範囲の道を自分で探す。無ければ、ゲームの長い経路だけを使う
};
class Walk {
  public:
    enum class State { Idle, Stopping, Path, Walking, Arrived, NoPath, Stuck };
    static constexpr int Reach = 8;           // 自分で道を探す範囲（上下左右のマス数）
    static constexpr unsigned Ahead = 12;     // 長い経路から先に取り出しておくマスの数
    static constexpr unsigned RetryLimit = 30, RetryWait = 10, YieldAfter = 2, YieldWait = 45, AvoidFrames = 90, FrameLimit = 5400;

    void Begin(Cell to) { *this = {}; to_ = to; state_ = State::Stopping; }
    void Cancel() { *this = {}; }
    State Get() const { return state_; }
    bool Busy() const { return state_ == State::Stopping || state_ == State::Path || state_ == State::Walking; }
    Cell Target() const { return to_; }
    Cell Heading() const { return heading_; } // 今向かっているマス。歩いていなければ (-1, -1)
    // これから通るマスか。
    bool Wants(Cell cell) const {
        if (!Busy()) return false;
        if (cell == heading_) return true;
        for (unsigned i = 0; i < count_; ++i) if (Cell(ahead_[i]) == cell) return true;
        return false;
    }

    // 住民の更新の中で毎フレーム 1 回。
    State Step(const WalkPort &port) {
        if (!Busy()) return state_;
        if (++frames_ > FrameLimit) return Finish(port, State::Stuck);
        if (avoid_frames_) --avoid_frames_;
        if (state_ == State::Stopping) {
            if (port.moving()) port.stop();
            else if (port.step_done()) state_ = State::Path;
            if (state_ != State::Path) return state_;
        }
        if (wait_) { --wait_; return state_; }
        if (state_ == State::Path) return FindPath(port);
        if (!port.step_done()) {
            const float left = port.distance(heading_);
            if (left < best_ - 0.5f) { best_ = left; still_ = 0; }
            else if (++still_ > port.patience()) { // 誰かと押し合っている
                avoid_ = heading_;
                avoid_frames_ = AvoidFrames;
                return Advance(port);
            }
            // 続ける印がある間は減速しない。最後のマスへ向かう間は立てず、ゲームに速さを落として立ち止まらせる。
            if (count_) port.keep_going();
            return state_;
        }
        if (port.here() == heading_) retries_ = 0;
        if (yielding_ && !count_) { // 脇へどいた。相手が通るのを待って、道を引き直す
            yielding_ = false;
            return Wait(port, YieldWait, State::Path);
        }
        if (!yielding_ && port.here() == to_) return Finish(port, State::Arrived); // 先に見る。経路の終わりは「次が無い」と区別できない
        return Advance(port);
    }

  private:
    static constexpr int Side = 2 * Reach + 1, Cells = Side * Side;
    static constexpr unsigned Capacity = 64;
    struct Spot { // 村のマスは 0〜127。人数分持つので小さくする
        std::int8_t x = 0, y = 0;
        Spot() = default;
        Spot(Cell cell) : x(std::int8_t(cell.x)), y(std::int8_t(cell.y)) {}
        operator Cell() const { return {x, y}; }
    };
    State Finish(const WalkPort &port, State state) {
        port.stop();
        count_ = 0;
        heading_ = {-1, -1};
        return state_ = state;
    }
    State Wait(const WalkPort &port, unsigned frames, State then) {
        port.stop();
        heading_ = {-1, -1};
        wait_ = frames;
        return state_ = then;
    }
    bool Passable(const WalkPort &port, Cell cell) const {
        return !(avoid_frames_ && cell == avoid_) && port.open(cell) && !port.taken(cell);
    }
    State FindPath(const WalkPort &port) {
        const Cell here = port.here();
        if (here == to_) return Finish(port, State::Arrived);
        count_ = 0;
        route_ = false;
        const int dx = to_.x - here.x, dy = to_.y - here.y;
        const bool near = dx >= -Reach && dx <= Reach && dy >= -Reach && dy <= Reach;
        if (!near || !Search(port, [&](Cell cell) { return cell == to_ ? 0 : -1; })) {
            if (port.finder && Finder::InReach(here, to_)) {
                // 人は見ない。人は動くので、そこへ行った時にその場でよける。
                const auto found = port.finder->Step(this, here, port.open, [&](Cell cell) { return cell == to_; });
                if (found == Finder::Result::Busy) return state_;
                if (found == Finder::Result::Found) {
                    count_ = port.finder->Path(ahead_, Capacity);
                    state_ = State::Walking;
                    return Advance(port);
                }
            }
            if (port.path_busy()) return state_; // 順番待ち。道が無いのとは分ける
            if (!port.path(to_)) return Finish(port, State::NoPath);
            route_ = true;
        }
        state_ = State::Walking;
        return Advance(port);
    }
    // 次のマスへ進む。ふさがっていたら、回り道、だめなら待つ・脇へどく、の順に試す。
    State Advance(const WalkPort &port) {
        const Cell here = port.here();
        for (Cell cell; route_ && count_ < Ahead;) {
            if (!port.next(cell)) route_ = false;
            else if (!(cell == here)) ahead_[count_++] = cell;
        }
        if (!count_) return Retry(port);
        if (!Beside(here, ahead_[0]) || !Passable(port, ahead_[0])) {
            // 先のマスのうち、一番近くへ戻れる所まで回り込む。
            if (!Search(port, [&](Cell cell) {
                    for (unsigned i = count_; i-- > 0;) if (Cell(ahead_[i]) == cell) return int(i);
                    return -1;
                })) return Retry(port);
        }
        heading_ = ahead_[0];
        for (unsigned i = 1; i < count_; ++i) ahead_[i - 1] = ahead_[i];
        --count_;
        still_ = 0;
        port.go(heading_);
        best_ = port.distance(heading_);
        return state_ = State::Walking;
    }
    State Retry(const WalkPort &port) {
        if (++retries_ > RetryLimit) return Finish(port, State::Stuck);
        yielding_ = false;
        // 回り道が無い。ほかの住民がこれから通る所にいるなら、通らないマスまでどく。
        if (retries_ > YieldAfter && port.wanted(port.here())) {
            const unsigned keep = count_;
            count_ = 0; // 見つかった道だけにする
            if (Search(port, [&](Cell cell) { return port.wanted(cell) ? -1 : 0; })) {
                route_ = false;
                yielding_ = true;
                return Advance(port);
            }
            count_ = keep;
        }
        return Wait(port, RetryWait, State::Path); // 通りたいマスは残す。相手が見て、どくかを決める
    }
    static bool Beside(Cell a, Cell b) {
        const int dx = a.x - b.x, dy = a.y - b.y;
        return dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1;
    }
    // 今のマスの周りだけを、近い順に探す。goal は、着いてよいマスなら 0 以上（ahead_ の中の番号）を返す。
    // 見つかれば、そこまでの道を ahead_ の、その番号より後ろの分の前へ入れる。
    template <class Goal> bool Search(const WalkPort &port, Goal goal) {
        constexpr Cell offsets[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
        enum : std::uint8_t { Unknown, Clear, Blocked };
        std::uint8_t kind[Cells]{}, from[Cells];
        std::uint16_t queue[Cells];
        bool seen[Cells]{};
        const Cell here = port.here();
        const auto cell_at = [&](int index) { return Cell{here.x - Reach + index % Side, here.y - Reach + index / Side}; };
        const auto clear = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= Side || y >= Side) return false;
            auto &k = kind[y * Side + x];
            if (k == Unknown) k = Passable(port, cell_at(y * Side + x)) ? Clear : Blocked;
            return k == Clear;
        };
        constexpr int Start = Reach * Side + Reach;
        unsigned head = 0, tail = 0;
        queue[tail++] = Start;
        seen[Start] = true;
        while (head < tail) {
            const int at = queue[head++], x = at % Side, y = at / Side;
            if (at != Start) if (const int index = goal(cell_at(at)); index >= 0) return Splice(at, from, offsets, cell_at, unsigned(index));
            for (unsigned d = 0; d < 8; ++d) {
                const int nx = x + offsets[d].x, ny = y + offsets[d].y;
                if (!clear(nx, ny) || seen[ny * Side + nx]) continue;
                if (d >= 4 && (!clear(nx, y) || !clear(x, ny))) continue; // 角は抜けない
                seen[ny * Side + nx] = true;
                from[ny * Side + nx] = std::uint8_t(d);
                queue[tail++] = std::uint16_t(ny * Side + nx);
            }
        }
        return false;
    }
    template <class At> bool Splice(int at, const std::uint8_t *from, const Cell *offsets, At cell_at, unsigned index) {
        Spot path[Capacity];
        unsigned length = 0;
        for (int i = at; i != Reach * Side + Reach; i -= offsets[from[i]].y * Side + offsets[from[i]].x) {
            if (length == Capacity) return false;
            path[length++] = cell_at(i);
        }
        Spot rest[Capacity];
        unsigned kept = 0;
        for (unsigned i = index + 1; i < count_; ++i) rest[kept++] = ahead_[i];
        if (length + kept > Capacity) { kept = 0; route_ = false; } // 続きは、着いてから引き直す
        count_ = 0;
        while (length) ahead_[count_++] = path[--length];
        for (unsigned i = 0; i < kept; ++i) ahead_[count_++] = rest[i];
        return true;
    }
    State state_ = State::Idle;
    Cell to_, heading_{-1, -1}, avoid_;
    Spot ahead_[Capacity]{};
    unsigned count_ = 0;
    bool route_ = false;    // ゲームの長い経路に、まだ続きがある
    bool yielding_ = false; // 脇へどいている
    float best_ = 0;
    unsigned frames_ = 0, retries_ = 0, wait_ = 0, still_ = 0, avoid_frames_ = 0;
};
} // namespace gohan::game::villager
