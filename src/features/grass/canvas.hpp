#pragma once
#include "game/grass_rules.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

// しばふエディターの中身: 描く・元に戻す・地図の見る所。ゲームに触らない（PC で試験する）。
namespace gohan::features::grass {
namespace land = game::grass;
using Cells = std::array<std::uint8_t, land::Bytes>; // ゲームの草の表と同じ並び

class Canvas {
  public:
    static constexpr std::size_t MaxPast = 60000; // 元に戻すために覚えるマスの数。超えたら古い筆から忘れる
    Canvas() : now_(std::make_shared<Cells>()) {}
    // 今の草と、地面ごとの上限（0 = 生えない）を入れてもらってから Begin。
    Cells &Now() { return *now_; }
    Cells &Most() { return most_; }
    void Begin() {
        first_ = saved_ = *now_;
        past_.clear();
        remembered_ = 0;
        drawing_ = false;
        Touch();
    }
    std::shared_ptr<const Cells> Share() const { return now_; } // 画面が読む
    const Cells &Saved() const { return saved_; }
    unsigned Revision() const { return revision_; }
    bool Changed() const { return changed_; }
    void Kept() { saved_ = *now_; Touch(); } // 村に反映した

    // 1 筆。離すまで、同じマスは 1 回だけ変わる。delta は足す濃さ（けすは負）。
    void Press() { stroke_.clear(); done_.reset(); drawing_ = true; }
    void Draw(land::Cell from, land::Cell to, int size, int delta) {
        if (!drawing_) return;
        const int steps = std::max(std::abs(to.x - from.x), std::abs(to.z - from.z));
        const auto before = stroke_.size();
        for (int i = 0; i <= steps; ++i) {
            const auto at = [&](int a, int b) { return steps ? a + ((b - a) * i * 2 + (b >= a ? steps : -steps)) / (2 * steps) : a; };
            Dab({at(from.x, to.x), at(from.z, to.z)}, size, delta);
        }
        if (stroke_.size() != before) Touch();
    }
    // 筆を離した。何か変わっていれば true。
    bool Release() {
        drawing_ = false;
        if (stroke_.empty()) return false;
        remembered_ += stroke_.size();
        past_.push_back(std::move(stroke_));
        stroke_ = {};
        while (remembered_ > MaxPast && past_.size() > 1) {
            remembered_ -= past_.front().size();
            past_.erase(past_.begin());
        }
        return true;
    }
    bool Undo() {
        if (drawing_ || past_.empty()) return false;
        for (const auto &c : past_.back()) (*now_)[c.at] = c.old;
        remembered_ -= past_.back().size();
        past_.pop_back();
        Touch();
        return true;
    }
    bool UndoAll() { // 開いた時の草へ
        if (drawing_ || *now_ == first_) return false;
        *now_ = first_;
        past_.clear();
        remembered_ = 0;
        Touch();
        return true;
    }
  private:
    struct Change { std::uint16_t at; std::uint8_t old; };
    void Touch() { ++revision_; changed_ = *now_ != saved_; }
    void Dab(land::Cell centre, int size, int delta) {
        for (int j = 0; j < size; ++j) for (int i = 0; i < size; ++i) {
            const int x = land::BrushStart(centre.x, size) + i, z = land::BrushStart(centre.z, size) + j;
            if (!land::InBrush(size, i, j) || x < 0 || z < 0 || x >= land::TownWidth || z >= land::TownHeight) continue;
            const auto at = std::size_t(land::Index(x, z));
            if (done_[at]) continue;
            done_[at] = true;
            auto &value = (*now_)[at];
            const int most = most_[at], next = std::max(0, delta > 0 ? std::max<int>(value, std::min(value + delta, most)) : value + delta);
            if (!most || next == value) continue;
            stroke_.push_back({std::uint16_t(at), value});
            value = std::uint8_t(next);
        }
    }
    std::shared_ptr<Cells> now_;
    Cells most_{}, saved_{}, first_{};
    std::bitset<land::Bytes> done_;
    std::vector<Change> stroke_;
    std::vector<std::vector<Change>> past_;
    std::size_t remembered_ = 0;
    unsigned revision_ = 0;
    bool drawing_ = false, changed_ = false;
};

// 地図の見る所。プレイヤーを真ん中にして、十字で動かした分だけずらす。村の外は見せない。
class Window {
  public:
    static constexpr int Width = 224, Height = 192, Scales = 3;
    void Begin() { scale_ = 1; off_x_ = off_y_ = 0; }
    int Pixels() const { return 2 << scale_; } // 1 マスの画素の数
    bool Zoom(int step) {
        const int next = std::clamp(scale_ + step, 0, Scales - 1);
        return next != std::exchange(scale_, next);
    }
    // プレイヤーの場所（マス。小数でよい）。
    void Follow(float x, float y) { me_x_ = x; me_y_ = y; }
    // 画素で動かす。端で止まり、止まった先へは溜めない。動いたら true。
    bool Push(int dx, int dy) {
        const float x = CentreX(), y = CentreY();
        const float to_x = Keep(x + float(dx) / float(Pixels()), Width, land::TownWidth), to_y = Keep(y + float(dy) / float(Pixels()), Height, land::TownHeight);
        if (to_x == x && to_y == y) return false;
        if (to_x != x) off_x_ = to_x - me_x_;
        if (to_y != y) off_y_ = to_y - me_y_;
        return true;
    }
    bool Home() { const bool any = off_x_ != 0 || off_y_ != 0; off_x_ = off_y_ = 0; return any; }
    // 村の左上から、地図の左上まで（画素）。
    int Left() const { return int(std::lround(CentreX() * float(Pixels()))) - Width / 2; }
    int Top() const { return int(std::lround(CentreY() * float(Pixels()))) - Height / 2; }
  private:
    float Keep(float centre, int size, int cells) const {
        const float half = float(size) / float(2 * Pixels());
        return std::clamp(centre, half, std::max(half, float(cells) - half));
    }
    float CentreX() const { return Keep(me_x_ + off_x_, Width, land::TownWidth); }
    float CentreY() const { return Keep(me_y_ + off_y_, Height, land::TownHeight); }
    int scale_ = 1;
    float me_x_ = 0, me_y_ = 0, off_x_ = 0, off_y_ = 0;
};
// 地図の中の画素が指すマス。left・top は描き始めた時の Window の値。
constexpr land::Cell CellAt(int x, int y, int left, int top, int pixels) { return {(left + x) / pixels, (top + y) / pixels}; }
} // namespace gohan::features::grass
