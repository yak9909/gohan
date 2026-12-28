#pragma once
#include "game/island_session_types.hpp"
#include <span>

namespace gohan::game::island_village_list {
// 駅の純正訪問先一覧を借りる。呼出元は下画面の貸出を隠した状態で Start する。
// Wire/Available/Start/Step/Cancel は通常のプラグインのフレーム接続から使用する。
bool Wire();
bool Available();
bool Start(std::span<const island_sessions::Session> sessions);
void Step();
bool Busy();
bool AcceptingInput();
// 詳細で参加を決めた時だけ一度返す。一覧と画面の完全な退場は Busy() で待つ。
bool TakeConfirmed(island_sessions::Session &session);
void Cancel();
// 退出通知からは合図だけを出す。通常終了でゲームを止めて仮想表を取り外し、
// 純正のプロセスへ破棄要求を残す。ゲームが資源の後始末を行う。
void StopForExit();
void Shutdown();
} // namespace gohan::game::island_village_list
