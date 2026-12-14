#pragma once
#include "ui/renderer/renderer.hpp"

// 下画面の長押しの進み具合のバー（マップエディターのスポイト）。触れた所のすぐ下（画面の下端なら上）に 44×8。
// 色はメニューの長押しのバーと同じ（2/5 未満は早い色、以降は遅い色）。
// 機能は Show で頼むだけ。描くのは下画面の器を持つメニューの画面（描画の器を増やさない）。全部ゲームのスレッド。
namespace gohan::ui::pick_bar {
void Show(float progress, int px, int py); // progress が負なら出さない
bool Visible();
void Draw(renderer::Canvas &bottom);
} // namespace gohan::ui::pick_bar
