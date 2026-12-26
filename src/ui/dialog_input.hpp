#pragma once
#include "game/lyt/dialog.hpp"
#include "ui/input/buttons.hpp"

// 確認の窓の操作。触れたまま外へ出ると離した事にならず、乗ったまま離した時だけ決まる。A = 右、B = 左。
namespace gohan::ui {
class DialogInput {
  public:
    using Button = game::lyt::Dialog::Button;
    // 毎フレーム。窓が消えた時に 1 回だけ、答えを返す。
    template <class Dialog> Button Step(Dialog &dialog, const input::Snapshot &pad, std::uint16_t pressed) {
        if (!dialog.Waiting()) {
            touching_ = pad.touching; // 開く前からの指は、離してから使う
            held_ = Button::None;
            inside_ = false;
            return dialog.TakeAnswer();
        }
        auto pick = Button::None;
        if (pad.touching) {
            const auto under = game::lyt::Dialog::HitTest(pad.x, pad.y);
            if (!touching_) held_ = under;
            touching_ = true;
            inside_ = held_ != Button::None && under == held_;
            dialog.SetPressed(inside_ ? held_ : Button::None);
        } else {
            if (touching_ && inside_) pick = held_;
            touching_ = inside_ = false;
            held_ = Button::None;
        }
        if (pick == Button::None && pressed & input::button::B) pick = Button::No;
        if (pick == Button::None && pressed & input::button::A) pick = Button::Yes;
        if (pick != Button::None) dialog.Decide(pick);
        return Button::None;
    }

  private:
    bool touching_ = false, inside_ = false;
    Button held_ = Button::None;
};
} // namespace gohan::ui
