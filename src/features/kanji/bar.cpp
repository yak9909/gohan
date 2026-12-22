#include "features/kanji/bar.hpp"
#include <algorithm>

namespace gohan::features::kanji {
void Bar::Set(std::span<const float> text_widths) {
    cells_.clear();
    cells_.reserve(text_widths.size());
    float x = 0;
    for (const float width : text_widths) {
        cells_.push_back({x, width + 2 * Pad});
        x += width + 2 * Pad + Gap;
    }
    scroll_.Stop();
    scroll_.scroll = 0;
    scroll_.max = cells_.empty() ? 0 : std::max(0.0f, x - Gap - float(Right - Left));
    // 前の候補の上で触れていた指で、新しい候補を決めない。
    selected_ = pressed_ = pulsed_ = -1;
}
float Bar::Pulse(int index, std::uint32_t now) const {
    const auto age = now - pulse_at_;
    return index == pulsed_ && age < PulseMs ? float(PulseMs - age) / float(PulseMs) : 0.0f;
}
void Bar::Reveal(int index) {
    const float view = float(Right - Left);
    const auto &cell = At(index);
    scroll_.Stop();
    if (cell.x < scroll_.scroll) scroll_.scroll = cell.x;
    else if (cell.x + cell.width > scroll_.scroll + view) scroll_.scroll = cell.x + cell.width - view;
    scroll_.Clamp();
}
void Bar::Move(int direction) {
    if (cells_.empty()) return;
    const int count = Count();
    selected_ = selected_ < 0 ? (direction < 0 ? count - 1 : 0) : (selected_ + direction + count) % count;
    pulsed_ = -1;
    Reveal(selected_);
}
int Bar::Hit(float x) const {
    const float inside = x - float(Left) + scroll_.scroll;
    for (int i = 0; i < Count(); ++i)
        if (inside >= At(i).x && inside < At(i).x + At(i).width) return i;
    return -1;
}
Bar::Tap Bar::Touch(const ui::input::Snapshot &pad, int shift, std::uint32_t now) {
    Tap tap = Tap::None;
    const bool pressed = pad.touching && !was_down_;
    was_down_ = pad.touching;
    if (pressed && pad.x >= X && pad.x < X + Width && pad.y >= Y + shift && pad.y < Y + Height + shift) {
        // 慣性で動いている最中に触れたら、止めるだけ。
        const bool flinging = scroll_.Press(float(pad.x), now);
        touching_ = true;
        pressed_ = flinging ? -1 : Hit(float(pad.x));
        return tap;
    }
    if (!touching_) {
        scroll_.Idle(now);
        return tap;
    }
    if (pad.touching) {
        scroll_.Hold(float(pad.x), now);
        if (scroll_.Scrolling()) pressed_ = -1;
        return tap;
    }
    if (!scroll_.Scrolling() && pressed_ >= 0 && pressed_ < Count() && Hit(float(int(scroll_.Position() + 0.5f))) == pressed_) {
        tap = selected_ == pressed_ ? Tap::Confirm : Tap::Focus;
        selected_ = pulsed_ = pressed_;
        pulse_at_ = now;
    }
    scroll_.Release(now);
    if (tap != Tap::None) Reveal(selected_);
    touching_ = false;
    pressed_ = -1;
    return tap;
}
void Bar::CancelTouch(bool still_down) {
    scroll_.Stop();
    touching_ = false;
    was_down_ = still_down;
    pressed_ = -1;
}
} // namespace gohan::features::kanji
