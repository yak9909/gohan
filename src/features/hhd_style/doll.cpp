#include "features/hhd_style/doll.hpp"
#include "features/hhd_style/rules.hpp"

namespace gohan::features::hhd_style {
namespace {
namespace clone = game::player_clone;
constexpr game::clone_math::Pose Stand{.yaw = 0, .pitch = 10, .x = 200, .y = 170, .zoom = 0.6f};
constexpr unsigned FadeFrames = 10;
} // namespace

void Doll::Open(const game::style::Choice &choice) {
    *this = {};
    settings_ = {.look = choice, .pose = Stand, .alpha = 0};
    clone::Set(settings_);
    clone::Show();
}
void Doll::Close() {
    clone::LeaveMenuScene();
    clone::Hide();
    entered_ = false;
}
void Doll::Turn(float slide, std::uint32_t now) {
    settings_.pose.yaw = Turned(settings_.pose.yaw, slide, now - turned_);
    turned_ = now;
}
bool Doll::ToggleHead() { return settings_.hide_head = !settings_.hide_head; }
void Doll::Step(const game::style::Choice &choice, bool shown) {
    settings_.look = choice;
    settings_.alpha = 0;
    if (!shown) { // 下画面をゲームに取り返されると、開いたまま吹き出しが消える。世界の描画を戻しておく
        clone::LeaveMenuScene();
        entered_ = false;
        fade_ = 0;
    } else if (!clone::Ready()) {} // 作っている間は出さない
    else if (!entered_) entered_ = clone::EnterMenuScene();
    else {
        if (fade_ < FadeFrames) ++fade_; // 薄い所から出すのは、開いた時の 1 回だけ
        settings_.alpha = 255 * fade_ / FadeFrames;
    }
    clone::Set(settings_);
}
} // namespace gohan::features::hhd_style
