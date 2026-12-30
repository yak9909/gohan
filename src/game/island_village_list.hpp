#pragma once
#include "game/island_session_types.hpp"
#include <span>

namespace gohan::game::island_village_list {
// 純正訪問先一覧を借りる。呼出元は下画面の貸出を隠した状態で Prepare/Start する。
// Wire/Available/Start/Step/Cancel は通常のプラグインのフレーム接続から使用する。
bool Wire();
enum class Preparation { Waiting, Ready, Error };
enum class Failure : unsigned char { None, Scene, Registry, Load, Relocation, Matching, Screen, Heap, Request, Profile, Actor, Install };
Failure LastFailure();
bool CanPrepare();
Preparation Prepare(); // 必要時だけゲーム自身の駅モジュールを一つ読み込む
bool Available();
bool ReleaseModule(); // 自分の読み込みだけ返却。先に純正画面の退場を待つ。
bool Start(std::span<const island_sessions::Session> sessions);
void Step();
bool Busy();
bool AcceptingInput();
// 詳細で参加を決めた時だけ一度返す。一覧と画面の完全な退場は Busy() で待つ。
bool TakeConfirmed(island_sessions::Session &session);
// 一覧を純正退場した後だけ、新規/検索の明示操作を一度返す。
enum class Choice : unsigned char { None, New, Search };
Choice TakeChoice();
// 通信要求の直前にBegin。更新中は旧行の決定を受け付けない。
// Finishがtrueを返すまで操作は保留。通信を開始できなかった時だけAbortで旧一覧へ戻る。
bool BeginRefresh();
bool FinishRefresh(std::span<const island_sessions::Session> sessions);
void AbortRefresh();
bool Refreshing();
void Cancel();
// 退出通知からは合図だけを出す。通常終了でゲームを止めて仮想表を取り外し、
// 純正のプロセスへ破棄要求を残す。ゲームが資源の後始末を行う。
void StopForExit();
void Shutdown();
} // namespace gohan::game::island_village_list
