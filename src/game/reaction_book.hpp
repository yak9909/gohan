#pragma once
namespace gohan::game::reaction_book {
// 起動時に入口を照合し、切替は画面の更新側で適用する。既存の習得欄には書かない。
bool Wire();
bool SetEnabled(bool enabled);
bool Enabled();
void StopForExit();
void Shutdown();
}
