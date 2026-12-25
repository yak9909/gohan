#pragma once
#ifdef GOHAN_DEV
#include "game/patch_set.hpp"

// 会話なしでカタログの画面を出している間、自分のプレイヤーと、上画面の左下の時計を止めておく。ゲームのスレッドから呼ぶ。
// 普段のカタログは会話の中で開くので、ゲームは両方とも会話の側で止めている。
namespace gohan::game::catalog_guard {
bool Wire();
// 毎フレーム呼ぶ。on の間は、プレイヤーに A・B・Y・十字の行動を始めさせず、時計を隠す。偽にすると元に戻す。
// 歩きは止めない（スライドパッドは入力の遮断で止める）。
void Step(bool on);
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::catalog_guard
#endif
