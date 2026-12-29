#pragma once
#include "game/island_session_types.hpp"
#include <span>

namespace gohan::game::island_search {
enum class Status { Idle, Connecting, Searching, Ready, Empty, Error, Cancelled };
bool Wire();
// ゲームのスレッド専用。通常フィールドの非通信時だけ開始し、接続済みなら借りる。
enum class Entry { Ready, Multiplayer, Field, Service, Framework, Mode, Unavailable, Busy, FriendLogin };
Entry CheckEntry();
bool CanStart();
bool Available(); // 接続・検索結果の有効性（検索jobがPendingならfalse）
// 一覧を保持できる同じ通信・本人・場面の状態。Refresh中も確認できる。
bool ConnectedForList();
// Ready/Emptyの同じ接続上で純正検索を再要求。成功すると旧Resultsは無効。
// 呼出元が更新間隔・一覧入力の保留を管理し、重複要求しない。
bool Refresh();
// 自分が始めた接続の取下げと排出。既存の接続は変更しない。
bool CloseConnection();
bool Start();
void Step();
void Cancel();
bool Busy();
// Busyの有限排出待ち期限を越えても純正job/接続返却が残ればfalse。
// 読み取り専用。接続の所有や取消は変更しない。
bool Drained();
Status State();
// Ready の間だけ有効。次の Start/Refresh/Cancel/Shutdown で無効になる。
std::span<const island_sessions::Session> Results();
unsigned Limit(); // 実際の純正一覧容量。未取得は0。
// 終了通知側から呼べる。待機やゲーム関数の呼び出しはしない。
void StopForExit();
void Shutdown();
}
