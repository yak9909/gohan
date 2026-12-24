#pragma once
#ifdef GOHAN_DEV
#include "game/patch_set.hpp"

// ゲームの 2D の画面が出入りする動きを、すぐ終わらせる。
namespace gohan::game::menu_motion {
void Wire();
Result Set(bool on);
bool IsActive();
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::menu_motion
#endif
