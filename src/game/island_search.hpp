#pragma once
#include "game/island_session_types.hpp"
#include <span>

namespace gohan::game::island_search {
enum class Status { Idle, Connecting, Searching, Ready, Empty, Error, Cancelled };
bool Wire();
// ゲームのスレッド専用。通常フィールドの非通信時だけ開始し、接続済みなら借りる。
bool CanStart();
bool Available(); // 接続・検索結果の有効性
// 自分が始めた接続の取下げと排出。既存の接続は変更しない。
bool CloseConnection();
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
