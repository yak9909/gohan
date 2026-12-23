#pragma once
#include <cstdint>

// 住民が歩く、広い範囲の最短の道を探す。全員で 1 つを使い回し、何フレームかに分けて進める。ゲームの長い経路は、村の大きな区切りをたどるので遠回りになる。
namespace gohan::game::villager {
struct Cell {
    int x = 0, y = 0;
    bool operator==(const Cell &) const = default;
};
class Finder {
  public:
    enum class Result { Busy, Found, None };
    static constexpr int Reach = 32, Side = 2 * Reach + 1; // 上下左右に、村の 2 区画分
    static constexpr unsigned Budget = 300, StealAfter = 20; // 1 フレームに調べるマスの数

    // 毎フレーム呼ぶ。Busy でなくなったら終わり。ほかの住民が使っている間も Busy。
    // open は立てるマス、goal は着いてよいマス。どちらも 1 マスに 1 回だけ聞く。
    template <class Open, class Goal> Result Step(const void *user, Cell start, Open open, Goal goal) {
        if (user_ && user_ != user && ++idle_ < StealAfter) return Result::Busy; // 持ち主が途中でやめていたら、もらう
        if (user_ != user || !(start == start_)) Begin(user, start);
        idle_ = 0;
        for (unsigned budget = Budget; budget && head_ < tail_; ++head_) {
            const int at = queue_[head_], x = at % Side, y = at / Side;
            if (goal(At(at))) { found_ = at; user_ = nullptr; return Result::Found; }
            for (unsigned d = 0; d < 8; ++d) {
                const int nx = x + offsets[d].x, ny = y + offsets[d].y;
                if (!Clear(nx, ny, open, budget) || From(nx, ny) < Fresh) continue;
                if (d >= 4 && (!Clear(nx, y, open, budget) || !Clear(x, ny, open, budget))) continue; // 角は抜けない
                From(nx, ny) = std::uint8_t(d);
                queue_[tail_++] = std::uint16_t(ny * Side + nx);
            }
        }
        if (head_ < tail_) return Result::Busy;
        user_ = nullptr;
        return Result::None;
    }
    // goal の中だけ: 今のマスまでの歩数。
    unsigned Depth() const {
        unsigned length = 0;
        for (int i = queue_[head_]; i != Start; i = Back(i)) ++length;
        return length;
    }
    // Found の直後だけ: 着いたマスと、そこまでの道の先頭から max マス。
    Cell Goal() const { return At(found_); }
    template <class Out> unsigned Path(Out *out, unsigned max) const {
        unsigned length = 0;
        for (int i = found_; i != Start; i = Back(i)) ++length;
        const unsigned kept = length < max ? length : max;
        for (int i = found_; i != Start; i = Back(i)) if (--length < kept) out[length] = At(i);
        return kept;
    }
    static bool InReach(Cell from, Cell to) {
        const int dx = to.x - from.x, dy = to.y - from.y;
        return dx >= -Reach && dx <= Reach && dy >= -Reach && dy <= Reach;
    }

  private:
    static constexpr Cell offsets[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    static constexpr int Start = Reach * Side + Reach;
    enum : std::uint8_t { Fresh = 8, Unknown, Blocked, Origin = 7 }; // from_: 0〜7 = 来た向き、Fresh = 通れるがまだ来ていない
    void Begin(const void *user, Cell start) {
        user_ = user;
        start_ = start;
        for (auto &from : from_) from = Unknown;
        from_[Start] = Origin;
        queue_[0] = Start;
        head_ = 0;
        tail_ = 1;
    }
    Cell At(int index) const { return {start_.x - Reach + index % Side, start_.y - Reach + index / Side}; }
    int Back(int index) const { return index - offsets[from_[index]].y * Side - offsets[from_[index]].x; }
    std::uint8_t &From(int x, int y) { return from_[y * Side + x]; }
    template <class Open> bool Clear(int x, int y, Open &open, unsigned &budget) {
        if (x < 0 || y < 0 || x >= Side || y >= Side) return false;
        auto &from = From(x, y);
        if (from == Unknown) {
            from = open(At(y * Side + x)) ? Fresh : Blocked;
            if (budget) --budget;
        }
        return from != Blocked;
    }
    const void *user_ = nullptr;
    Cell start_;
    unsigned head_ = 0, tail_ = 0, idle_ = 0;
    int found_ = Start;
    std::uint8_t from_[Side * Side]{};
    std::uint16_t queue_[Side * Side]{};
};
} // namespace gohan::game::villager
