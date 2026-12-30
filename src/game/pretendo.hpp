#pragma once
#include "game/patch_set.hpp"

// Pretendo（有志の代わりのサーバー）で、ゲームの通信を使えるようにする。
namespace gohan::game::pretendo {
void Wire();
void Shutdown();
Result Set(bool on); // 次にサーバーへつなぐ時から効く
bool IsOn();
Result Keep(unsigned fixes); // Fix の組。守り（掲示板・村のデータ・マイデザイン・島の展示）のほかは、Set(true) の間だけ効く
// 前に聞いてから防いだ守りの、Fix の組。
unsigned TakeBlocked();
} // namespace gohan::game::pretendo
