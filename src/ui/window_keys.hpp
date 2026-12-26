#pragma once
#include "game/choice_window.hpp"
#include "ui/input/buttons.hpp"

namespace gohan::ui {
// ゲームの窓へ渡すボタン。
inline game::MenuKeys WindowKeys(const input::Snapshot &pad) {
    const auto held = [&pad](std::uint16_t mask) { return (pad.buttons & mask) != 0; };
    namespace button = input::button;
    return {held(button::A), held(button::B), held(button::Up), held(button::Down), held(button::Left), held(button::Right)};
}
} // namespace gohan::ui
