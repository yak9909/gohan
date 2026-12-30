#pragma once
#include "game/patch_set.hpp"

// Pretendo（有志の代わりのサーバー）で、ゲームの通信を使えるようにする。
namespace gohan::game::pretendo {
void Wire();
void Shutdown();
Result Set(bool on); // 次にサーバーへつなぐ時から効く
bool IsOn();
Result Keep(unsigned fixes); // Fix の組。掲示板と村のデータの守りのほかは、Set(true) の間だけ効く
// 長すぎる掲示板の書き込みを切り詰めた事があれば、一度だけ true。
bool TakeBlocked();
// 壊れた村のデータを捨てた事があれば、一度だけ true。
bool TakeBlockedTown();
} // namespace gohan::game::pretendo
