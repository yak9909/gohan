#pragma once
#include "ui/renderer/renderer.hpp"
#include <string_view>

// 上画面左下に出す小さな文字表示。メニューの描画器に合流させる。
// 全部ゲームのスレッドから呼ぶ。visible=false で消す。
namespace gohan::ui::feet_label {
void Set(bool visible, std::uint16_t id, std::uint16_t flags, std::string_view name);
// 終了時だけ別のスレッドから呼べる。表示を取り下げ、以後の Set を受け付けない。
void Stop();
bool Visible();
std::uint32_t Revision();
// 右端の上限を指すと、縮小地図などの横幅を避ける。通常も通知の左側に収める。
// 書体の準備や描画容量が足りなければ false（次のフレームで再試行）。
bool Paint(renderer::Canvas &canvas, int right_limit = 400);
}
