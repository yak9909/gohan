#pragma once
#include "game/patch_set.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// ゲームの収納の画面（タンスと子の棚）を、検索の結果を出す「クローゼット」として開く。
// タンスを作る時に印を付けて仮想表を写しに替え、子の棚も自分で作って品の読み書きを検索の結果へ向ける。
// 保存の収納は読み書きしない。取り出しても残り（複製元）、持ち物から棚へ移した品は消える。
// フックは起動時に入れる。以下の関数はゲームのスレッド（毎フレームの処理）から呼ぶ。
namespace gohan::game::closet {
inline constexpr unsigned SlotsPerPage = 10;
inline constexpr std::size_t MaxItems = 0x7FFE;
inline constexpr std::uint32_t EmptyItem = 0x7FFE; // 品の 4 B（ID 0x7FFE・旗 0）
inline constexpr std::uint32_t ChestMenu = 61;      // 収納の画面のメニューの番号
inline constexpr std::uint32_t ChatMenu = 5;        // 普通のチャット

// ---- 規則（PC で試験する）----
inline unsigned PageCount(std::size_t items) {
    return std::max<unsigned>(1u, static_cast<unsigned>((items + SlotsPerPage - 1) / SlotsPerPage));
}
// 棚の UI の番号から結果の位置。今のページ（1 から）の 10 枠の外・ページが範囲外なら -1。
inline long SlotIndex(unsigned base, unsigned page, unsigned ui, std::size_t items) {
    if (ui < base || ui - base >= SlotsPerPage || !page || page > PageCount(items)) return -1;
    return static_cast<long>((page - 1) * SlotsPerPage + (ui - base));
}
// 前・次のボタン。先頭と末尾は巡回する。
inline unsigned StepPage(unsigned page, unsigned count, bool previous) {
    if (previous) return page <= 1 ? count : page - 1;
    return page >= count ? 1 : page + 1;
}
// 十字で溜まった前・次の数をまとめてページへ（取りこぼした分を一気に走らせない）。
inline unsigned ShiftPages(unsigned page, unsigned count, unsigned before, unsigned after) {
    return ((page - 1) + (after % count) + count - (before % count)) % count + 1;
}
// 10 枠ごとに空で埋める。品が無い・多すぎる・初めの位置が外なら false。
inline bool PadItems(std::vector<std::uint32_t> &items, std::size_t initial) {
    if (items.empty() || items.size() > MaxItems || initial >= items.size()) return false;
    items.resize((items.size() + SlotsPerPage - 1) / SlotsPerPage * SlotsPerPage, EmptyItem);
    return true;
}

// ---- 導入 ----
Result Wire();
void Shutdown();
bool Wired();

// ---- ゲームのスレッド ----
// 開く準備。印を付けた後に作られた収納の画面だけを自分の物にする。room は開いた部屋（変われば閉じる）。
void Arm(std::uint32_t room);
void Disarm();
// 閉じる要求（読み込み中なら画面に破棄を求め、表示中ならメニューの閉じる知らせを立てる）。
void RequestClose();
bool CloseRequested();
// 自分の画面がある。
bool Present();
// 自分の画面が破棄された（一度だけ true）。
bool TakeGone();
// 読み込みの段（3 以上で表示中）。画面が無ければ 0。
unsigned BuildStep();
// 棚の確保に失敗した（一度だけ true）。
bool TakeAllocFailed();
// 検索の結果を渡す（10 枠ごとに埋めた物）。棚があればページを作り直す。
void SetItems(std::vector<std::uint32_t> &&items, unsigned initial);
void ClearItems();
// 十字の送り。画面が待機の時だけページを動かし、動かしたら音。
void ShiftPages(unsigned before, unsigned after);
// 表示中で閉じる要求があれば、メニューの閉じる知らせを立てる。
void SignalClose();
// メニューの旗の「入場を始めた」「閉じる知らせ」を下ろす（下画面を隠したまま閉じたので、タブが消費しない）。
void ClearMenuFlags();

// 状態の読み取りとゲームへの要求。
std::uint32_t Room();
void *Manager();
bool PlayerReady();
bool RequestOpen();
std::uint8_t MenuOpenState();
// メニューの画面の一覧がチャットの窓とキーボードの 2 つだけ（普通のチャットが開いている）。
bool OnlyChat(void *manager);
// チャットの窓・キーボードが消え、メニューが空で待機している。
bool ChatGone(void *manager);
// 下画面を隠したまま普通のチャットを開く（メニュー 5 の要求、タブの選択を 6、背景の退場）。
// タブが待機で、メニューが空の時だけ。出したら true。
bool ReopenChat(void *manager);
// 開き直したチャットが入力待ちになった。
bool ChatWaiting(void *manager);
// タブをチャットの終わり待ちへ（閉じたら普通にチャットから戻る）。
void WaitChatEnd(void *manager);
} // namespace gohan::game::closet
