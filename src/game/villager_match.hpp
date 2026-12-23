#pragma once
#include "game/villager_plan.hpp"

// 何人かの住民に、対象を 1 つずつ割り当てる。1 人ずつ近い物を取らせると、後の人が遠回りになるので、全員の合計で決める。
namespace gohan::game::villager {
// 費用の合計が一番小さい割り当て（ハンガリアン法）。行 = 人、列 = 物。割り当てられない組の費用は Never にする。
template <unsigned MaxRows, unsigned MaxColumns> class Match {
  public:
    using Cost = long long;
    static constexpr Cost Never = 1LL << 40;
    // out[行] = 列。割り当てられなければ -1。人が余る時は、合計が小さくなる人を選ぶ。
    template <class CostOf> void Solve(unsigned rows, unsigned columns, CostOf cost_of, int *out) {
        const unsigned all = columns + rows; // 後ろの rows 列は「割り当て無し」
        for (unsigned j = 0; j <= all; ++j) { column_[j] = 0; owner_[j] = 0; }
        for (unsigned i = 0; i <= rows; ++i) row_[i] = 0;
        for (unsigned i = 1; i <= rows; ++i) {
            owner_[0] = i;
            unsigned at = 0;
            for (unsigned j = 0; j <= all; ++j) { least_[j] = Never * 4; used_[j] = false; }
            do {
                used_[at] = true;
                const unsigned owner = owner_[at];
                Cost step = Never * 4;
                unsigned next = 0;
                for (unsigned j = 1; j <= all; ++j) {
                    if (used_[j]) continue;
                    const Cost cost = (j <= columns ? cost_of(owner - 1, j - 1) : Never) - row_[owner] - column_[j];
                    if (cost < least_[j]) { least_[j] = cost; from_[j] = at; }
                    if (least_[j] < step) { step = least_[j]; next = j; }
                }
                for (unsigned j = 0; j <= all; ++j) {
                    if (used_[j]) { row_[owner_[j]] += step; column_[j] -= step; } else least_[j] -= step;
                }
                at = next;
            } while (owner_[at]);
            for (; at; at = from_[at]) owner_[at] = owner_[from_[at]];
        }
        for (unsigned i = 0; i < rows; ++i) out[i] = -1;
        for (unsigned j = 1; j <= columns; ++j) if (owner_[j] && cost_of(owner_[j] - 1, j - 1) < Never) out[owner_[j] - 1] = int(j) - 1;
    }

  private:
    static constexpr unsigned Size = MaxRows + MaxColumns + 1;
    Cost row_[MaxRows + 1], column_[Size], least_[Size];
    unsigned owner_[Size], from_[Size];
    bool used_[Size];
};

// 1 人の住民から、候補の物それぞれへの、実際に歩く道のり。
class Survey {
  public:
    static constexpr unsigned Max = 16;
    static constexpr unsigned Limit = 48, NoPath = 2000; // これより遠い所は、まっすぐ測った歩数に NoPath を足して比べる
    Cell cells[Max]{};
    std::uint16_t paths[Max]{};
    unsigned count = 0;

    void Begin(Cell here) {
        for (unsigned i = 0; i < count; ++i) paths[i] = std::uint16_t(NoPath + Steps(cells[i], here));
        left_ = count;
    }
    // 毎フレーム。済んだら true。
    template <class Open, class CanStand> bool Step(Finder &finder, Cell here, Open open, CanStand can_stand) {
        if (!left_) return true;
        const auto found = finder.Step(this, here, open, [&](Cell cell) {
            const unsigned depth = finder.Depth();
            for (unsigned i = 0; i < count; ++i)
                if (paths[i] >= NoPath && Steps(cell, cells[i]) == 1 && can_stand(cell, cells[i])) { paths[i] = std::uint16_t(depth); --left_; }
            return !left_ || depth >= Limit;
        });
        return found != Finder::Result::Busy;
    }
    // その物までの道のり。候補に無ければ -1。
    int To(Cell cell) const {
        for (unsigned i = 0; i < count; ++i) if (cells[i] == cell) return paths[i];
        return -1;
    }

  private:
    unsigned left_ = 0;
};
} // namespace gohan::game::villager
