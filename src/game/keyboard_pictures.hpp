#pragma once
#include <cstdint>

// 今のキー配列の空白のキーの絵を、描画の常駐の領域へ写す。ゲームのスレッド。
namespace gohan::game::keyboard_pictures {
bool Supported();
// キーボードがある間、毎フレーム呼ぶ。keyset は今のキー配列（切り替えの途中は nullptr）。
void Step(std::uint8_t *keyboard, const void *keyset);
bool Ready();
} // namespace gohan::game::keyboard_pictures
