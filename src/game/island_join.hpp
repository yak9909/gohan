#pragma once
#include "game/island_session_types.hpp"

namespace gohan::game::island_join {
enum class Status { Idle, Validating, Armed, Started, Unavailable, Failed, Cancelled };
bool Wire();
// チケットの決定を一回だけ受け取る。現在の部屋で純正検索をやり直し、成功した時だけ出航先を予約。
bool Start(island_sessions::Session selected);
// 一覧の「新規」でだけ予約。既存セッションの検索・選択は不要。
// 出航時にゲーム自身の新規作成を一度だけ使う。一覧の貸出は呼出元が返す。
bool StartNew();
bool DepartNow();
void Step();
bool Busy();
Status State();
void Cancel();
void StopForExit();
void Shutdown();
}