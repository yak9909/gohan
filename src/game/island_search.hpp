#pragma once
#include "game/island_session_types.hpp"
#include <span>

namespace gohan::game::island_search {
enum class Status { Idle, Connecting, Searching, Ready, Empty, Error, Cancelled };
bool Wire();
// ゲームのスレッド専用。純正フレンド通信が接続済みで、他の通信がない時だけ。
bool Available();
bool Start();
void Step();
void Cancel();
bool Busy();
Status State();
// Ready の間だけ有効。次の Start/Cancel/Shutdown で無効になる。
std::span<const island_sessions::Session> Results();
unsigned Limit(); // 実際の純正一覧容量。未取得は0。
// 終了通知側から呼べる。待機やゲーム関数の呼び出しはしない。
void StopForExit();
void Shutdown();
}
