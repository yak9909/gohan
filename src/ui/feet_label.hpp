#pragma once
#include "ui/renderer/renderer.hpp"
#include <string_view>

// 上画面右下に出す小さな文字表示。メニューの描画器に合流させる。
// 全部ゲームのスレッドから呼ぶ。空の文字で消す。
namespace gohan::ui::feet_label {
void Set(std::string_view text);
// 終了時だけ別のスレッドから呼べる。表示を取り下げ、以後の Set を受け付けない。
void Stop();
bool Visible();
std::uint32_t Revision();
// 書体の準備や描画容量が足りなければ false（次のフレームで再試行）。
bool Paint(renderer::Canvas &canvas);
}
