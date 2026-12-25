#pragma once
#include "game/preview_pose.hpp"
#include "ui/input/buttons.hpp"

// 「まわす」の操作。ふだんは自動で回り、タブに触ると、指と L・R で好きな向きに回せる。PC で試験する。
namespace gohan::features::item_model {
class Turner {
  public:
    enum class Event { None, Opened, Closed, Refused };
    // 見本が替わった。start は、自動で回る初めの向き。
    void Reset(std::uint16_t start) {
        const bool draining = draining_ || on_;
        *this = {};
        angle_ = start;
        draining_ = draining; // 押したままのボタンは、離すまで渡さない
    }
    // 毎フレーム。live: カタログが操作を受ける間。shown: 回す見本が出ている。tab: 触れているのがタブの上か。
    Event Step(const ui::input::Snapshot &pad, bool live, bool shown, bool tab) {
        namespace button = ui::input::button;
        const auto down = std::uint16_t(pad.buttons & ~previous_);
        previous_ = pad.buttons;
        const bool first = pad.touching && !touching_, released = !pad.touching && touching_;
        const bool was_inside = inside_;
        touching_ = pad.touching;
        if (draining_ && !on_ && !pad.touching && !pad.buttons) draining_ = false;
        if (!on_) angle_ = std::uint16_t(angle_ + Step_);
        if (back_) --back_;
        if (!live || (on_ && !shown)) {
            const bool closed = on_;
            Leave(!live);
            pressing_ = inside_ = false;
            return closed ? Event::Closed : Event::None;
        }
        if (first && !draining_) pressing_ = tab;
        inside_ = pressing_ && pad.touching && tab;
        if (released && pressing_) {
            pressing_ = false;
            if (!was_inside) return Event::None;
            if (on_) { Leave(false); return Event::Closed; }
            if (!shown) return Event::Refused;
            spin_ = Current();
            back_ = 0;
            across_ = down_ = 0;
            on_ = true;
            return Event::Opened;
        }
        if (!on_) return Event::None;
        if (down & button::B) { Leave(false); return Event::Closed; }
        Turn(pad, first);
        return Event::None;
    }
    bool On() const { return on_; }
    bool Pressed() const { return inside_; }
    // カタログへ、ボタンとタッチを渡さない間。
    bool Holds() const { return on_ || draining_ || pressing_; }
    game::model_preview::Spin Current() const {
        namespace pose = game::model_preview;
        const auto automatic = pose::Upright(angle_);
        if (on_) return spin_;
        return back_ ? pose::Between(automatic, spin_, Ease(float(back_) / Back)) : automatic;
    }

  private:
    static constexpr std::uint16_t Step_ = 256; // 1 フレームに回る角度。ゲームのカタログの家具と同じ
    static constexpr unsigned Back = 12;        // 自動の向きへ戻るフレーム
    static constexpr float Grip = 0.0125f;      // 指の 1 画素で回る角度。見本の手前の面が、ほぼ指に付いてくる
    static constexpr float Roll = 0.06f;        // L・R を押している間、1 フレームに回る角度
    static constexpr float Fade = 0.88f, Rest = 0.0008f; // 指を離した後、滑って止まる
    static float Ease(float t) { return t * t * (3 - 2 * t); }
    void Leave(bool at_once) {
        if (!on_) return;
        on_ = false;
        draining_ = true;
        back_ = at_once ? 0 : Back;
    }
    void Turn(const ui::input::Snapshot &pad, bool first) {
        namespace button = ui::input::button;
        if (pad.touching && !pressing_) {
            across_ = first ? 0 : float(pad.x - x_) * Grip;
            down_ = first ? 0 : float(pad.y - y_) * Grip;
        } else {
            across_ *= Fade;
            down_ *= Fade;
            if (std::fabs(across_) + std::fabs(down_) < Rest) across_ = down_ = 0;
        }
        x_ = pad.x;
        y_ = pad.y;
        const float roll = Roll * float(int(bool(pad.buttons & button::L)) - int(bool(pad.buttons & button::R))); // L = 左回り、R = 右回り
        if (across_ != 0 || down_ != 0 || roll != 0) spin_ = game::model_preview::Then(game::model_preview::Nudge(across_, down_, roll), spin_);
    }
    game::model_preview::Spin spin_;
    std::uint16_t angle_ = 0, previous_ = 0;
    unsigned back_ = 0;
    float across_ = 0, down_ = 0;
    int x_ = 0, y_ = 0;
    bool on_ = false, touching_ = false, pressing_ = false, inside_ = false, draining_ = false;
};
} // namespace gohan::features::item_model
