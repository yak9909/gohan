#pragma once
#include "core/limits.hpp"
#include "menu/binding.hpp"
#include "menu/hotkey.hpp"
#include "menu/notice.hpp"
#include "menu/persist.hpp"
#include "menu/timing.hpp"
#include "menu/types.hpp"

// メニューのエンジン。フォルダの移動・選択・編集・適用待ち・適用と差し戻し・ホットキー・待機・確認・排他を持つ。
// 描画・コントローラ・スレッド・時計に依存しない。入力（held）と時刻（now、ミリ秒）は引数で渡す。
// 呼び出しは 1 つのスレッドから行う（ゲームの描画スレッドを想定）。
namespace gohan::menu {
// 項目ごとの状態。編集値 value と適用値 applied を分ける（機能が読むのは applied）。
struct ItemState {
    s32 value = 0;
    s32 applied = 0;
    u16 hotkey = 0;
    u16 applied_hotkey = 0;
    s32 fixed_value = 0;
    u32 feedback_until = 0;
    bool effect = false;   // 効果が入っているか（Patch に is_active が無い時の記録）
    bool seen = false;     // 通知済みの効果
    bool available = true; // ゲームの値を読めた（source が game の項目）
    bool fixed = false;
    bool fixed_failed = false; // 固定の間の入れ直し失敗は 1 回だけ通知する
    bool restore_wait = false; // 起動時の戻しを待っている（ゲームの値の読み取り・ON のトグルの効果）
    bool mode_active = false;
    bool hold_active = false;
    bool feedback = false; // 「実行した」表示の間
};

enum class DialogKind : u8 { None, Close, ApplyAll, RevertAll, Action, Erase, Ask };
// 画面側が用意する入力の要求。結果は SubmitUi / CancelUi で返す。
enum class UiKind : u8 { None, Number, Slider, List, CheckList, Key, TriggerInput, Actions, Reorder, Settings };
struct UiRequest {
    UiKind kind = UiKind::None;
    u16 item = kNoItem;
};

// 行の見た目。描画はこれを読むだけにする。
struct RowView {
    const ItemDef *def = nullptr;
    // 値欄の文字（OFF／待機／ON／予約／OK／動作中、選択の名前など）。入り切らない文字は、丸ごと出ない。
    // 選択の名前の長さは、メニューの表を作る時に検査する（tools の VALUE_BYTES と同じ）。
    char value[64]{};
    bool button = false;  // 実行の項目（ボタンの見た目）
    bool pending = false; // 適用待ち（黄色）
    bool disabled = false; // 灰色。カーソルは置ける
    bool locked = false;  // 値の固定中（値欄を水色）
};

// 機能からの質問（DialogKind::Ask）。初めは「キャンセル」を選んでおく。
struct Question {
    const char *text = "";
    const char *yes = ""; // 承諾のボタンの字。終わるまで残る物を渡す
    void (*answer)(bool yes) = nullptr;
};

struct NoticeSink {
    void (*emit)(void *user, const Notice &notice) = nullptr;
    void *user = nullptr;
};

class Engine {
  public:
    Engine(const ItemDef *defs, std::size_t count);

    // ---- 結び付け ----
    bool Bind(const Bound &bound); // 範囲外・振る舞いの不一致・二重は false
    bool BindAll(const Bound *bounds, std::size_t count);
    void SetNoticeSink(NoticeSink sink) { sink_ = sink; }
    void SetDevVisible(bool visible) { dev_visible_ = visible; }
    void SetReservedHotkeys(u16 mask) { reserved_ = mask; } // メニューの開閉などに使うボタン。ホットキーに使えない

    // ---- 入力と時刻 ----
    void Open(u32 now); // 同じ起動中の位置を再利用し、使えない位置だけ補正する。
    bool RequestClose(u32 now); // 適用待ちがあれば確認ダイアログを出して false
    // 一覧の外の画面（デスクトップ）が項目を出している間。決定・確認・入力の枠をその画面から使える（一覧は開かない）。
    // 開く時にゲームの値を読む。閉じる時は適用待ちがあれば確認を出して false（確認で適用すると閉じる）。
    void OpenHosted(u32 now);
    bool CloseHosted(u32 now);
    bool Hosted() const { return hosted_; }
    u16 SettingsRoot() const { return settings_.root; }
    // 旧一覧の入力解釈と、状態の更新。新しい画面は LegacyInput を呼ばず Update だけを呼ぶ。
    // held は閉時の Hold 機能に使う。Update 自体は押下・反復・長押し・ホットキー発火を解釈しない。
    void LegacyInput(u32 now, u16 held);
    void Update(u32 now, u16 held);
    void Frame(u32 now, u16 held); // 互換用: LegacyInput → Update
    // 選択・道筋を差し替えずに項目を操作する。確認・入力中には新しい要求を開かない。
    void Activate(u16 item, u32 now);
    void OpenMode(u16 item, u32 now); // 画面（mode）を開く。開いていれば、画面でなければ、何もしない
    bool OpenHotkey(u16 item);
    bool OpenActions(u16 item);
    void Press(u16 key, u32 now, bool repeated = false);
    // タッチで行を選ぶ。今のフォルダの見える項目で、ダイアログと入力 UI が無い時だけ。
    bool Select(u16 item);

    // ---- 確認ダイアログ ----
    DialogKind Dialog() const { return dialog_; }
    bool DialogYes() const { return dialog_yes_; }
    u16 DialogItem() const { return dialog_item_; } // Action の確認の対象（無ければ kNoItem）
    void Confirm(bool yes, u32 now);
    // 機能からの質問を出す。ほかの確認か入力の枠が出ていれば false。
    bool Ask(const Question &question);
    // 出ている質問を、答えを返さずに閉じる（聞く理由が無くなった時）。
    void CancelAsk();
    // 自分の質問だけを取り下げる。別の機能の確認を消さない。
    bool Asking(void (*answer)(bool)) const { return answer && dialog_ == DialogKind::Ask && ask_.answer == answer; }
    void CancelAskFor(void (*answer)(bool)) { if (Asking(answer)) CancelAsk(); }
    const char *AskText() const { return ask_text_; }
    const char *AskYes() const { return ask_.yes; }

    // ---- 入力 UI ----
    UiRequest Ui() const { return ui_; }
    void SubmitUi(s32 value, u32 now);
    // 枠を開いたまま値を入れる（apply = immediate の複数選択だけ。押し切るボタンの枠の A）。要求は消さず、その場で適用する。
    bool EditUi(s32 value);
    void CancelUi();

    // ---- 編集 ----
    bool SetValue(u16 item, s32 value);
    bool SetHotkey(u16 item, u16 mask);
    bool Commit(u16 item, u32 now);
    bool CommitAll(u32 now);
    void Discard(u16 item);
    void DiscardAll();
    bool SetFixed(u16 item, bool on, u32 now);
    // 固定した順（仮のフォルダ「固定中の項目」の並び。保存では固定の記録の順になる）。
    std::size_t FixedCount() const { return fixed_count_; }
    const u16 *FixedOrder() const { return fixed_order_; }
    // 固定中の項目の並べ替えの決定（SetFavoriteOrder と同じ検査。並びが変わった時だけ版の数を増やす。通知は出さない）。
    bool SetFixedOrder(const u16 *items, std::size_t count);
    // 仮のフォルダの種類と件数。一番上のお気に入り（kFavoritesFolder）と設定画面の「お気に入り」「固定中の項目」が対象。
    // 種類が None の物は普通のフォルダか項目（件数は 0）。
    ListKind ListOf(u16 folder) const;
    std::size_t ListCount(u16 folder) const;

    // ---- 設定画面 ----
    // 設定画面の項目（spec の [[settings]] の根・保存を全て消す・トグルを全て保持・押し切るボタン）を結ぶ。
    struct SettingsItems {
        u16 root = kNoItem;
        u16 erase = kNoItem;
        u16 keep = kNoItem;
        u16 press_through = kNoItem;
    };
    void BindSettings(const SettingsItems &items);
    bool OpenSettings(u32 now); // 一覧で START を押した時。Shell が UiKind::Settings の要求を受けて呼ぶ
    bool InSettings() const { return in_settings_; }
    // 設定画面の行（保持設定など。仮のフォルダ「固定中の項目」「お気に入り」の外）の中か。X・L を始めず、帯は設定画面の案内。
    bool InSettingsRows() const;
    bool HasSettings() const { return settings_.root != kNoItem; }
    bool InSettingsTree(u16 item) const;
    u16 DeferKeys() const;      // 押し切るボタン（key のビット。既定は START だけ）
    u32 EraseCount() const { return erase_count_; } // 保存を全て消した回数（保存の書き込みを頼む目印）

    bool SetFavorite(u16 item, bool on);
    bool IsFavorite(u16 item) const;
    std::size_t FavoriteCount() const { return favorite_count_; }
    const u16 *FavoriteOrder() const { return favorites_; }
    bool SetFavoriteOrder(const u16 *items, std::size_t count);
    std::size_t Actions(u16 item, ItemAction *out) const; // out は kMaxActions 個。副作用なし
    bool RunAction(u16 item, ActionKind kind, u32 now);
    u32 Revision() const { return revision_; }
    void SetKeepToggles(bool on);
    bool KeepToggles() const { return keep_toggles_; }

    // ---- 保存と起動時の戻し（ファイルには触れない。形式は persist.hpp） ----
    persist::Rules PersistRules() const;
    void Capture(persist::Saved &out) const; // 覚える物を写す（版の数が変わった時に保存する写し）
    // 起動の直後に 1 回だけ呼ぶ（結び付け・SetReservedHotkeys・SetDevVisible の後で、最初のフレームの前）。
    // 版の数は増やさない。待つ物は毎フレームの処理で戻し、全て片付いたら通知を 1 つ出す。
    // 隠れている項目（開発版の項目を出していない時の dev の項目）の記録は、何も入れず数えない。
    void Restore(const persist::Saved &saved);
    std::size_t RestoreWaiting() const { return restore_waiting_; } // 戻しを待っている物の数

    // ---- 照会 ----
    bool Visible() const { return visible_; }
    std::size_t Count() const { return count_; }
    const ItemDef &Def(u16 item) const;
    const ItemState &State(u16 item) const;
    s32 Applied(u16 item) const { return state_[item].applied; }
    bool ReadSetting(u16 item, s32 &value) const;
    // 設定の値を機能から書く（範囲外は false）。メニューで決めた時と同じく適用する（覚えるかは項目の決まりのまま）。
    bool WriteSetting(u16 item, s32 value);
    std::size_t Depth() const { return depth_; }
    u16 Folder() const { return stack_[depth_]; }
    // 入ったフォルダの道筋。level 0 は根（kNoItem）、1 以降は入った順（お気に入りの中のフォルダは仮のフォルダを経由する）。
    u16 FolderAt(std::size_t level) const { return level <= depth_ ? stack_[level] : kNoItem; }
    u16 Selected() const { return selection_[depth_]; }
    // 見える子の並び。返り値は out に書いた数（capacity 個まで）。
    std::size_t Children(u16 folder, u16 *out, std::size_t capacity) const;
    u16 FirstVisible(u16 folder) const;
    u16 NextVisible(u16 item) const { return NextVisible(Folder(), item); }
    u16 NextVisible(u16 folder, u16 item) const;
    bool IsChild(u16 folder, u16 item) const;
    bool Hidden(u16 item) const;
    bool Disabled(u16 item) const;
    bool Dirty(u16 item) const;
    std::size_t DirtyCount() const;
    bool EffectOn(u16 item) const; // 効果の ON/OFF（項目の ON/OFF とは別）
    RowView View(u16 item) const;
    // 長押し中（X／L）の進み具合。千分率。muted は 2/5 未満（灰色で描く）。
    bool HoldProgress(u32 now, u32 *permille, bool *muted, u16 *key) const;

  private:
    // 一覧または設定画面の、フォルダの道筋と選択。
    struct Position {
        std::size_t depth = 0;
        u16 stack[timing::kMaxDepth]{};
        u16 selection[timing::kMaxDepth]{};
    };
    // engine_core.cpp
    bool Has(u16 item) const { return item < count_; }
    bool HasValue(u16 item) const;
    bool CanFix(u16 item) const;
    bool RemembersValue(u16 item) const;
    bool IsFixedList(u16 folder) const { return ListOf(folder) == ListKind::Fixed; }
    bool IsFavoritesList(u16 folder) const { return ListOf(folder) == ListKind::Favorites; }
    // カーソルを置ける行か。灰色の行は飛ばすが、0 件の仮のフォルダ（灰色で入れないだけ）は選べる。
    bool CanSelect(u16 item) const;
    u16 FirstChild(u16 folder) const;
    u16 NextChild(u16 folder, u16 item) const;
    bool CondHolds(const Cond &cond) const;
    u16 PrevVisible(u16 item) const;
    void Emit(const Notice &notice);
    void Move(int direction, bool wrap);
    void Back(u32 now);
    void Adjust(u16 item, int direction);
    bool ReadGame(u16 item);
    void ReadGameValues();
    void RestorePosition();
    void Hide(u32 now);
    // engine_edit.cpp
    bool CommitBody(u16 item, u32 now);
    bool ApplyValue(u16 item);
    void DriveFixed();
    // engine_action.cpp
    Result SetEffect(u16 item, bool on);
    void Deactivate(u16 item, u32 now);
    void TurnedOff(u16 item);
    Result Resume(u16 item); // 固定・戻しの入れ直し
    void TurnedOn(u16 item);
    void DeactivateGroup(u16 item, u32 now);
    void RunTrigger(u16 item, u32 input, u32 now);
    void ToggleMode(u16 item, u32 now);
    void Fire(u16 item, u32 now);
    void Tick(u32 now, u16 held);
    void Poll();
    void OpenDialog(DialogKind kind, u16 item);
    // engine_persist.cpp
    void AppendRecord(persist::Saved &out, u16 item) const;
    void RestoreRecord(const persist::Record &record);
    void SetRestored(u16 item, s32 value);
    bool RestoreWanted(u16 item) const;
    void DriveRestore(u16 item);
    void FinishRestore(u16 item, bool restored);
    void NotifyRestore();
    // engine_settings.cpp
    void SavePosition(Position &to) const;
    void LoadPosition(const Position &from);
    void LeaveSettings(u32 now);
    // 設定画面の仮のフォルダ（固定中の項目・お気に入り）で、行を外して空になったら、親へ戻り、その仮のフォルダの行を選ぶ。
    void LeaveEmptyList(u16 folder);
    bool RemoveFixedRow(u16 item, u32 now);
    void EraseAll(u32 now);
    // engine_input.cpp
    void Repeat(u16 held, u16 pressed, u32 now);
    void PressMenu(u16 key, u32 now, bool repeated);
    void PressDialog(u16 key, u32 now);
    void FinishHold(u32 now, bool released);

    const ItemDef *defs_;
    std::size_t count_;
    ItemState state_[core::limits::MenuItems]{};
    Bound bound_[core::limits::MenuItems]{};
    bool is_bound_[core::limits::MenuItems]{};
    NoticeSink sink_{};
    u16 favorites_[core::limits::MenuItems]{};
    std::size_t favorite_count_ = 0;
    u16 fixed_order_[core::limits::MenuItems]{};
    std::size_t fixed_count_ = 0;
    u32 revision_ = 0;
    u32 erase_count_ = 0;
    // 起動時の戻し: 待っている物・戻した数・戻せなかった数（通知の件数）。
    u16 restore_waiting_ = 0;
    u16 restore_done_ = 0;
    u16 restore_failed_ = 0;
    bool restore_notice_ = false; // 戻しの通知をまだ出していない
    bool keep_toggles_ = false;
    bool dev_visible_ = false;
    u16 reserved_ = 0;
    SettingsItems settings_{};
    bool in_settings_ = false;
    Position main_position_{};     // 設定画面の間の一覧の位置（閉じた時と戻る時に使う）
    Position settings_position_{}; // 設定画面の中の位置（同じ起動中は保つ）
    bool settings_position_saved_ = false;

    bool visible_ = false;
    bool hosted_ = false; // 一覧の外の画面が開いている（OpenHosted）
    std::size_t depth_ = 0;
    u16 stack_[timing::kMaxDepth]{};
    u16 selection_[timing::kMaxDepth]{};
    DialogKind dialog_ = DialogKind::None;
    bool dialog_yes_ = true;
    u16 dialog_item_ = kNoItem;
    Question ask_{};
    char ask_text_[core::limits::MenuText]{};
    UiRequest ui_{};
    u16 prev_held_ = 0;
    u32 repeat_at_[4]{};

    bool hold_active_ = false;
    u16 hold_key_ = 0;
    u32 hold_start_ = 0;
};
} // namespace gohan::menu

namespace gohan::menu {
// 構成の接続点が一つのエンジンを結ぶ。照会はゲームのスレッドだけ。
void SetSettingsEngine(Engine *engine);
bool ReadSetting(u16 item, s32 &value);
bool WriteSetting(u16 item, s32 value);
bool Ask(const Question &question);
void CancelAsk();
bool Asking(void (*answer)(bool));
void CancelAskFor(void (*answer)(bool));
bool ItemOn(u16 item, bool &fixed); // 効果のある項目が ON か。止まった時の記録にも使うので、読むだけ
} // namespace gohan::menu
