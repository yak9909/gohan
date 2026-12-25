#pragma once
#ifdef GOHAN_DEV
#include "game/patch_set.hpp"

// 開発用: 屋外の丸みと、屋外のカメラの画角。
namespace gohan::game::field_view {
void Wire();
// 物の位置を、地面の丸みに沿わせずに置く。地面の形そのものは変わらない。
Result SetFlat(bool on);
bool FlatActive();
bool FlatWaiting(); // 切り替えたが、まだ効いていない（屋外にいる）
// 屋外の縦の画角。Step を毎フレーム、ゲームのスレッドで呼ぶ。
Result SetWide(bool on);
bool WideActive();
void SetAngle(int degrees);
void Step();
bool Crowded(); // 物が多いので、描く範囲を画角いっぱいまで広げずに止めている
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::field_view
#endif
