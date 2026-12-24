#pragma once
#include "core/limits.hpp"
#include "menu/binding.hpp"

namespace gohan::menu {
// 通知の共通の形。題と本文を文字列で持ち、失敗は赤で出す。文言はここだけが決める。
struct Notice {
    char title[core::limits::MenuText];
    char message[core::limits::MenuText];
    bool red;
};
// 機能からメニューへ一つの通知を渡す。満杯なら false。表示側がフレームごとに受け取る。
bool PostNotice(const Notice &notice);
bool TakeNotice(Notice &notice);
// 機能が自分の文言で知らせる時に使う。長い文は字の境目で切る。満杯なら false。
bool PostText(const char *title, const char *message, bool red = false);

void NoticeEffect(Notice &notice, const char *label, bool on); // 〈名前〉を有効／無効にしました（無効は赤）
// 機能が自分で外した。why は「〜ので」。kept: 固定か待機で、項目は ON のまま
void NoticeStopped(Notice &notice, const char *label, const char *why, bool kept);
void NoticeExecuted(Notice &notice, const char *label);        // ACTION / 〈名前〉を実行しました
void NoticeFailed(Notice &notice, const char *label, Result result);
void NoticeHoldCancelled(Notice &notice, bool apply); // HOLD / 全適用（全戻し）をキャンセルしました
void NoticeHotkeyConflict(Notice &notice, const char *label, const char *other);
void NoticeItemAction(Notice &notice, const char *action, const char *label);
void NoticeEraseAll(Notice &notice); // 保存を全て消す（全て最初に戻しました）
void NoticeRestored(Notice &notice);                    // 前回の状態 / メニューを読み込みました（件数は出さない）
void NoticeRestoreFailed(Notice &notice, unsigned failed); // 前回の状態 / m 件は失敗（赤。戻した数は出さない）
const char *FailureText(Result result);
} // namespace gohan::menu
