#pragma once
#include "ui/candidate_bar.hpp"
#include "ui/input/buttons.hpp"
#include "ui/timed_repeat.hpp"

// 候補欄の右の「全選択」と、右上の「←」「→」のタッチ。描画とゲームには触れない。
namespace gohan::features::kanji {
class Keys {
  public:
    using Key = ui::candidate_bar::Key;
    // 左右は押した瞬間と、押し続けて 200 ms 後から 60 ms ごと。全選択はキーの上で離した時。
    Key Touch(const ui::input::Snapshot &pad, int shift, std::uint32_t now) {
        const Key over = pad.touching ? ui::candidate_bar::KeyAt(pad.x, pad.y - shift) : Key::None;
        const bool pressed = pad.touching && !was_down_;
        was_down_ = pad.touching;
        if (pressed) held_ = over;
        if (held_ == Key::None) return Key::None;
        if (!pad.touching) {
            const Key key = held_ == Key::SelectAll && inside_ ? held_ : Key::None;
            Cancel(false);
            return key;
        }
        inside_ = over == held_;
        if (held_ == Key::SelectAll) return Key::None;
        if (!inside_) return Key::None; // 指が外れている間は止め、戻ったら続ける
        return repeat_.Step(1, now) ? held_ : Key::None;
    }
    void Cancel(bool still_down) {
        held_ = Key::None;
        inside_ = false;
        was_down_ = still_down;
        repeat_.Reset();
    }
    bool Capturing() const { return held_ != Key::None; }
    Key Shown() const { return inside_ ? held_ : Key::None; }

  private:
    Key held_ = Key::None;
    bool inside_ = false, was_down_ = false;
    ui::TimedRepeat repeat_{{200, 60}};
};
} // namespace gohan::features::kanji
