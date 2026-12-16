#include "game/page_slider.hpp"
#include <algorithm>
#include <cmath>

namespace gohan::game {
namespace {
constexpr float Epsilon = 1.1921e-7f;
constexpr float Gain = 0.2f, SpeedMax = 25.0f, SpeedMin = 0.5f; // 1 ページ送りの寄せ
constexpr float Friction = 0.9f, CoastStart = 1.0f;
constexpr float DragScale = 0.00625f, DragStart = 0.05f; // 横に合計 8 画素で引き始める

// 残りの 2 割ずつ寄せる。1 歩は SpeedMin 以上 SpeedMax 以下で、目標を越えない。
float Approach(float current, float target) {
    const float step = (target - current) * Gain;
    if (step > -SpeedMin && step < SpeedMin)
        return step > 0 ? std::min(current + SpeedMin, target) : std::max(current - SpeedMin, target);
    return current + std::clamp(step, -SpeedMax, SpeedMax);
}
} // namespace

void PageSlider::Place() {
    const int page = int(std::floor(-position_ / width_ + 0.5f));
    for (int p = page - 1; p <= page + 1; ++p) {
        const int frame = (p % Frames + Frames) % Frames;
        page_[frame] = p;
        x_[frame] = position_ + float(p) * width_;
        if (p == page) center_ = frame;
    }
}
float PageSlider::Move(float delta) {
    if (delta >= -Epsilon && delta <= Epsilon) return 0;
    const float last = -(width_ * float(pages_ - 1));
    float got = delta, next = position_ + delta;
    if (next >= 0) {
        got = delta - next;
        next = 0;
    } else if (next <= last) {
        got = last - position_;
        next = last;
    }
    position_ = next;
    moved_ += got;
    Place();
    return got;
}
void PageSlider::Reset(float width, int pages, float position) {
    width_ = width;
    pages_ = std::max(pages, 1);
    Restore(position);
}
void PageSlider::Restore(float position) {
    position_ = std::isfinite(position) ? std::clamp(position, -(width_ * float(pages_ - 1)), 0.0f) : 0.0f;
    moved_ = target_ = velocity_ = 0;
    state_ = State::Wait;
    touching_ = false;
    Place();
}
void PageSlider::TouchStart(float x) {
    state_ = State::Wait; // 滑っている間も掴み直せる
    touching_ = true;
    start_x_ = last_x_ = x;
    travelled_ = velocity_ = 0;
}
bool PageSlider::TouchMove(float x) {
    if (!touching_) return false;
    const float delta = x - last_x_;
    last_x_ = x;
    travelled_ += std::fabs(delta * DragScale);
    velocity_ = 0.5f * velocity_ + 0.5f * delta;
    if (state_ == State::Wait) {
        if (pages_ <= 1 || travelled_ < DragStart) return false;
        state_ = State::Drag;
        moved_ = 0;
        Move(x - start_x_); // 引き始めるまでの分も動かす
        return true;
    }
    if (state_ != State::Drag) return false;
    Move(delta);
    return true;
}
void PageSlider::TouchEnd() {
    touching_ = false;
    if (state_ != State::Drag) return;
    velocity_ = std::clamp(velocity_, -SpeedMax, SpeedMax);
    state_ = std::fabs(velocity_) >= CoastStart ? State::Coast : State::Wait;
}
bool PageSlider::RequestStep(bool previous) {
    if (state_ != State::Wait || pages_ <= 1) return false;
    const int page = Current();
    if (previous ? page <= 0 : page >= pages_ - 1) return false;
    moved_ = 0;
    target_ = -width_ * float(page + (previous ? -1 : 1)) - position_;
    state_ = State::Slide;
    return true;
}
void PageSlider::Step() {
    if (state_ == State::Coast) {
        const float got = Move(velocity_);
        velocity_ *= Friction;
        if (std::fabs(velocity_) < SpeedMin || std::fabs(got) <= Epsilon) state_ = State::Wait;
    } else if (state_ == State::Slide) {
        if (std::fabs(Move(Approach(moved_, target_) - moved_)) <= Epsilon) state_ = State::Wait;
    }
}
} // namespace gohan::game
