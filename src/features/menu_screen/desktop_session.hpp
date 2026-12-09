#pragma once
#include "core/input_block.hpp"
#include "menu/desktop_dialog.hpp"
#include "menu/desktop_paint.hpp"
#include "menu/desktop_state.hpp"
#include "menu/engine.hpp"
#include "menu/pointer.hpp"
#include "ui/input/buttons.hpp"
#include "ui/renderer/renderer.hpp"

// デスクトップ型メニュー: 下画面のタッチをゲームに渡さず、そのドラッグでカーソルを動かす。
// 下画面は借りない（ゲームの画面のまま。2026-12-09 利用者の指示）。上画面に窓・タスクバー・カーソルを描く
// （見た目は menu/desktop_paint）。開発版の入口から開く。
// ゲームの描画スレッド（menu_screen の毎フレームの処理）だけが使う。
namespace gohan::features::menu_screen {
class DesktopSession {
  public:
    void RequestOpen() { open_requested_ = true; }
    bool Active() const { return active_; }
    // 1 フレーム。select は開閉の頼み（SELECT の押下はここでも pad から見る）。menu_busy は一覧・確認が開いている
    // （その間は開かない）。戻り値は SELECT を使ったか（一覧に渡さず、押されたままのボタンも無視させる）。
    // modal: 入力の枠・確認が出ている（その間はボタンを枠に渡し、カーソルは止める）。
    bool Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy, bool modal,
              menu::Engine &engine);
    // 入力の枠・確認に渡すボタン。左クリックのボタンを決定（A）、右クリックのボタンを取消（B）として足す
    // （割り当ての記録中はそのまま）。
    std::uint16_t ModalButtons(std::uint16_t buttons, bool capturing) const;
    // 左・右クリックに使うボタン（設定の複数選択。ボタンのビット）。0 なら既定（R・L）。
    void SetClickButtons(std::uint16_t left, std::uint16_t right);
    // 上画面に描く（Begin 済みの Canvas を渡す）。開いていない時は何も描かない。
    void DrawTop(ui::renderer::Canvas &canvas, const menu::Engine &engine) const;
    // 下画面: 数値の入力欄をクリックした時の数字のキー。出していない時は描かない（BottomVisible が偽）。
    bool BottomVisible() const { return active_ && dialog_.BottomKeypad(); }
    void DrawBottom(ui::renderer::Canvas &canvas) const;
    core::input_block::Claim Demand() const;

  private:
    bool active_ = false;
    bool open_requested_ = false;
    bool touch_armed_ = false; // 開いた時に触れていた指は、一度離すまで使わない
    std::uint16_t prev_held_ = 0;
    std::uint16_t ignored_held_ = 0; // 開いた時に押されていたボタン。離すまで押し続けの操作に使わない
    menu::desktop::Desktop desktop_;
    menu::desktop::Pointer pointer_;
    menu::desktop::Snapshot kept_{};
    bool has_kept_ = false;
    // 連続のスクロール: 十字の上下を押している間、時間に比例して画素単位で動かす（窓の scroll は画素）。
    int scroll_dir_ = 0;
    std::uint32_t scroll_start_ = 0, last_now_ = 0;
    float scroll_frac_ = 0;
    void StepScroll(std::uint32_t now, int dir, std::uint16_t target, const menu::Engine &engine);
    // タスクバーのボタンの位置（描いた時に書き、次のフレームのクリックで使う）。
    mutable menu::desktop::TaskbarLayout taskbar_{};
    void Open(menu::Engine &engine, std::uint16_t held, std::uint32_t now);
    bool closing_ = false; // SELECT で閉じようとして、適用待ちの確認を待っている
    void Close();
    void Click(const menu::desktop::PointerEvent &event, menu::Engine &engine, std::uint32_t now);
    // 入力の窓（数値・選ぶ・複数選択・確認）。エンジンの要求に合わせて出す。
    menu::desktop::InputDialog dialog_{};
    // 右クリックのメニュー（開いた時の {窓, 項目} が対象）と、説明の吹き出し。
    mutable menu::desktop::ContextMenu context_{};
    mutable bool context_placed_ = false;
    int context_x_ = 0, context_y_ = 0;
    bool context_fresh_ = false; // 開いたフレーム（そのフレームの X・Y は使わない）
    void RunContext(const menu::desktop::ContextEntry &entry, menu::Engine &engine, std::uint32_t now);
    std::uint16_t tip_window_ = 0, tip_item_ = 0xFFFF;
    std::uint32_t tip_since_ = 0;
    int tip_x_ = -1, tip_y_ = -1;
    bool tip_pinned_ = false; // 「説明」で出した（カーソルが動くまで出す）
    bool modal_ = false;
    std::uint16_t left_buttons_ = ui::input::button::R, right_buttons_ = ui::input::button::L;
    // 効果音: タップの「離す」を鳴らす時刻（0 は無し）、ホイールの刻みのたまり。
    std::uint32_t tap_up_at_ = 0;
    int wheel_px_ = 0;
    bool wheel_started_ = false;
    void StepTooltip(std::uint32_t now, const menu::Engine &engine);
    const char *Tooltip(std::uint32_t now, const menu::Engine &engine) const;
    std::uint32_t now_ = 0;
};
} // namespace gohan::features::menu_screen
