#pragma once
#include "core/input_block.hpp"
#include "menu/action_list.hpp"
#include "menu/engine.hpp"
#include "menu/modal.hpp"
#include "menu/notices.hpp"
#include "menu/panel.hpp"
#include "menu/reorder.hpp"

// 上画面のメニュー。エンジンにボタンを渡し、一覧・説明・確認・入力の枠・通知を描く。
// 描画先は Surface、時刻はミリ秒で、どちらも引数で受ける（CTRPF にもゲームにも依存しない）。
// 呼び出しは毎フレーム 1 つのスレッドから（Step → Draw の順）。
namespace gohan::menu {
struct ShellConfig {
    int screen_width = 400;
};

class Shell {
  public:
    Shell(Engine &engine, ShellConfig config);

    // 開閉。ダイアログや入力の枠が出ている間は何もしない。
    void Toggle(u32 now);
    // 毎フレーム。toggle は外から来た開閉の要求。Select（Up を押していない時）でも開閉する。
    void Step(u32 now, const Input &input, bool toggle);
    // この瞬間に押されているボタンを、離すまでメニューの入力に使わない（開閉にも使わない）。
    // 外のメニュー（CTRPF）が閉じた直後など、押したままのボタンが新しい押下に見える時に、次の Step の前に呼ぶ。
    void IgnoreHeld(u16 held) { ignored_ = static_cast<u16>(ignored_ | held); }
    // 何か描くものがある（メニュー・動き・ダイアログ・通知）。偽になったら空の画面を 1 回描けば足りる。
    bool NeedsDraw(u32 now) const;
    // 通知を除いた一覧・説明・入力枠の表示。ゲーム側の常時表示との重なりを避ける。
    bool ContentNeedsDraw(u32 now) const;
    core::input_block::Claim InputDemand() const;
    void Notify(const Notice &notice, u32 now) { notices_.Add(notice, now); }
    void Draw(Surface &surface, u32 now);
    // 下画面の数字のキーボード。出ていない時は描かない。
    bool BottomVisible(u32 now) const { return entry_.Pad().Visible(now); }
    void DrawBottom(Surface &surface, u32 now) const { entry_.Pad().Draw(surface, now); }

    Engine &engine() { return engine_; }
    const Panel &panel() const { return panel_; }
    const NoticeQueue &notices() const { return notices_; }
    bool Modal() const {
        return (!defer_ && engine_.Dialog() != DialogKind::None) || entry_.Active() || list_.Open() || reorder_.Open();
    }
    // 別の画面（デスクトップ）が自分の入力の窓で答える間は、確認と入力の枠（ボタンの割り当てを除く）を出さない。
    void SetDeferUi(bool on) { defer_ = on; }

  private:
    static void OnNotice(void *self, const Notice &notice);

    Engine &engine_;
    ShellConfig config_;
    Panel panel_;
    Entry entry_;
    ActionList list_; // R の操作のリスト（通知より上に描く）
    Reorder reorder_; // お気に入りの並べ替え（行は Panel が写しの順で描く）
    NoticeQueue notices_;
    motion::Tween modal_;
    motion::Tween dialog_close_; // 答えを選んで閉じた確認と操作案内の退場（1 → 0）
    DialogView closing_{};       // 退場中の確認の写し（決定した答えを保つ）
    u32 now_ = 0;
    u16 prev_held_ = 0;
    u16 ignored_ = 0; // 離すまで入力に使わないボタン
    bool was_modal_ = false;
    bool pad_touch_ = false; // キーボードに触れた指。閉じた後も、離すまでゲームに渡さない
    bool defer_ = false;
};
} // namespace gohan::menu
