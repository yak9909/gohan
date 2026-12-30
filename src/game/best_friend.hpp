#pragma once
#include "game/patch_set.hpp"

namespace gohan::game::best_friend {
bool Wire();
void Shutdown();
Result Set(bool on);
bool IsActive();
// ゲームのフレームで進める。しずえの実際の退場要求時だけ起動補完の印を渡す。
void Step();
void MarkStartup();
// 一覧の要求から画面・通信の所有を返すまで。メニュー側からも呼べる。
void SetIslandBusy(bool busy);
void StopForExit();
} // namespace gohan::game::best_friend
