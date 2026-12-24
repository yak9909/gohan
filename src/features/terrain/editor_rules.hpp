#pragma once
#include "game/terrain_board.hpp"
#include <algorithm>
#include <array>
#include <vector>

// 地形エディターの中身（選ぶ・替える・戻す・一覧を送る）。ゲームには触れない。PC で試験する。
namespace gohan::features::terrain {
namespace land = game::terrain;
class Session {
  public:
    static constexpr int Columns = 2, Rows = int(land::View::Shown) / Columns;
    void Begin(const land::Map &map, const land::Assets &assets) {
        first_ = map_ = map;
        shapes_ = assets.shapes;
        bytes_ = assets.bytes;
        past_.clear();
        told_ = 0;
        cell_ = int(land::At(3, 3));
        tab_ = land::Tab::Fit;
        List(true);
    }
    const land::Map &Now() const { return map_; }
    bool Changed() const { return map_ != first_; }
    int Cell() const { return cell_; }
    land::Tab Current() const { return tab_; }
    void Select(int cell) { cell_ = cell; List(true); }
    void Move(int dx, int dy) {
        const int x = std::clamp(cell_ % int(land::Width) + dx, 0, int(land::Width) - 1), y = std::clamp(cell_ / int(land::Width) + dy, 0, int(land::Height) - 1);
        if (const int next = x + y * int(land::Width); next != cell_) Select(next);
    }
    void Show(land::Tab tab) { if (tab != tab_) { tab_ = tab; List(true); } }
    void Turn(int step) { Show(land::Tab((int(tab_) + step + int(land::Tab::Count)) % int(land::Tab::Count))); }
    game::lyt::ScrollKnob Knob() const { return {(int(list_.size()) + Columns - 1) / Columns, Rows}; }
    int LastRow() const { return Knob().Last(); }
    int Row() const { return row_; }
    void Scroll(int row) { row_ = std::clamp(row, 0, LastRow()); }
    // 一覧の見えている i 番目。無ければ -1。
    int Number(int i) const {
        const auto at = std::size_t(row_ * Columns + i);
        return at < list_.size() ? int(list_[at].number) : -1;
    }
    // 次の、つながる形（ボタンだけで選ぶ時）。無ければ -1。
    int Next() const {
        std::size_t at = 0;
        while (at < list_.size() && list_[at].number != map_[std::size_t(cell_)]) ++at;
        for (std::size_t k = 1; k <= list_.size(); ++k) if (const auto &c = list_[(at + k) % list_.size()]; c.fits && c.number != map_[std::size_t(cell_)]) return c.number;
        return -1;
    }
    // 替える前に聞く理由。1 つの区画では 1 回だけ。
    template <class KindOf> unsigned Asks(std::uint16_t number, KindOf kind) const {
        return told_ >> cell_ & 1 ? 0 : land::Cautions(unsigned(cell_), map_[std::size_t(cell_)], number, kind);
    }
    void Agree() { told_ |= std::uint64_t(1) << cell_; }
    bool Put(std::uint16_t number) {
        auto &at = map_[std::size_t(cell_)];
        if (at == number) return false;
        past_.push_back({cell_, at});
        at = number;
        List(false);
        return true;
    }
    bool Undo() {
        if (past_.empty()) return false;
        const auto last = past_.back();
        past_.pop_back();
        map_[std::size_t(last.cell)] = last.number;
        cell_ = last.cell;
        List(true);
        return true;
    }
    bool UndoAll() {
        const bool any = !past_.empty();
        past_.clear();
        map_ = first_;
        List(true);
        return any;
    }
    unsigned Percent() const {
        std::array<std::uint32_t, land::Cells> sizes{};
        for (unsigned i = 0; i < land::Cells; ++i) sizes[i] = map_[i] < bytes_.size() ? bytes_[map_[i]] : 0;
        const auto need = land::Needed(sizes);
        return unsigned((std::uint64_t(need) * 100 + land::ModelMemory - 1) / land::ModelMemory); // 切り上げ。100 を超えたら入らない
    }
    void Fill(land::View &v) const {
        v.map = map_;
        v.changed = 0;
        for (unsigned i = 0; i < land::Cells; ++i) if (map_[i] != first_[i]) v.changed |= std::uint64_t(1) << i;
        v.cell = cell_;
        v.tab = tab_;
        v.chosen = -1;
        for (int i = 0; i < int(land::View::Shown); ++i) {
            const auto at = std::size_t(row_ * Columns + i);
            v.items[i] = at < list_.size() ? land::View::Item{int(list_[at].number), list_[at].fits} : land::View::Item{};
            if (at < list_.size() && list_[at].number == map_[std::size_t(cell_)]) v.chosen = i;
        }
        v.knob = Knob();
        v.row = float(row_);
        v.percent = Percent();
        v.decide = Changed() && v.percent <= 100;
    }
  private:
    void List(bool home) {
        list_ = land::Choices(shapes_, map_, unsigned(cell_), tab_);
        if (home) { // 今の物が見える所から
            row_ = 0;
            for (std::size_t i = 0; i < list_.size(); ++i) if (list_[i].number == map_[std::size_t(cell_)]) Scroll(int(i) / Columns - 1);
        }
        Scroll(row_);
    }
    struct Past { int cell; std::uint16_t number; };
    land::Map map_{}, first_{};
    std::vector<land::Shape> shapes_;
    std::vector<std::uint32_t> bytes_;
    std::vector<land::Choice> list_;
    std::vector<Past> past_;
    std::uint64_t told_ = 0;
    int cell_ = 0, row_ = 0;
    land::Tab tab_ = land::Tab::Fit;
};
// 触れている間の扱い。押した部品だけが相手で、指が外れると戻り、乗せ直すとまた沈む。乗ったまま離した時だけ決まる。
struct Hold {
    static constexpr int First = 11, Next = 3; // 矢印を押し続けた時の間（フレーム）。ゲームと同じ
    land::Target target;
    bool inside = false, again = false; // again: 押し続けの 2 回目から
    int count = 0;
    void Begin(land::Target t) { target = t; inside = false; }
    // 指の下の物を渡す。矢印を動かす時なら true。
    bool Step(land::Target under) {
        const bool on = target.kind && under == target, first = on && !inside;
        inside = on;
        if (!on || (target.kind != land::Target::Up && target.kind != land::Target::Down)) return false;
        if (first) { count = First; again = false; return true; }
        if (--count > 0) return false;
        count = Next;
        return again = true;
    }
};
} // namespace gohan::features::terrain
