#pragma once
#include "menu/touch_scroll.hpp"
#include "ui/input/buttons.hpp"
#include <cstdint>
#include <span>
#include <vector>

// 候補欄の並び・選択・タッチ。描画とゲームには触れない。座標は下画面の画素、時刻はミリ秒。
namespace gohan::features::kanji {
class Bar {
  public:
    // 欄は x 1〜278、y 49〜67。枠の 1 画素を除いた中に候補を並べる。
    static constexpr int X = 1, Y = 49, Width = 278, Height = 19;
    static constexpr int Pad = 4, Gap = 2;
    static constexpr int Left = X + 1, Right = X + Width - 1;
    static constexpr std::uint32_t PulseMs = 160;
    enum class Tap { None, Focus, Confirm }; // 1 回目は選ぶだけ、選んである候補をもう一度で入力
    struct Cell { float x = 0, width = 0; };

    // 候補の文字の幅を渡して並べ直す。まだどれも選ばない。
    void Set(std::span<const float> text_widths);
    void Clear() { Set({}); }
    int Count() const { return int(cells_.size()); }
    const Cell &At(int index) const { return cells_[std::size_t(index)]; }
    // 画面での左端。
    float ScreenX(int index) const { return float(Left) + At(index).x - scroll_.scroll; }
    int Selected() const { return selected_; }
    // 押している候補も選んだ物と同じ見た目にする。
    bool Lit(int index) const { return index == selected_ || (touching_ && !scroll_.Scrolling() && index == pressed_); }
    // 決めた候補を光らせる濃さ（0〜1）。
    float Pulse(int index, std::uint32_t now) const;
    // 端では反対の端へ回る。未選択からは、右で最初、左で最後。
    void Move(int direction);
    bool MoreLeft() const { return scroll_.scroll > 0; }
    bool MoreRight() const { return scroll_.scroll < scroll_.max; }

    // shift は開閉のアニメのずれ。欄で始めた指は、離すまで Capturing が真。
    Tap Touch(const ui::input::Snapshot &pad, int shift, std::uint32_t now);
    bool Capturing() const { return touching_; }
    void CancelTouch(bool still_down);

  private:
    int Hit(float x) const;
    void Reveal(int index);
    std::vector<Cell> cells_;
    menu::TouchScroll scroll_;
    int selected_ = -1, pressed_ = -1, pulsed_ = -1;
    bool touching_ = false, was_down_ = false;
    std::uint32_t pulse_at_ = 0;
};
} // namespace gohan::features::kanji
