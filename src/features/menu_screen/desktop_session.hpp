#pragma once
#include "core/input_block.hpp"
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
    bool Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy,
              menu::Engine &engine);
    // 上画面に描く（Begin 済みの Canvas を渡す）。開いていない時は何も描かない。
    void DrawTop(ui::renderer::Canvas &canvas, const menu::Engine &engine) const;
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
    void Open(const menu::Engine &engine, std::uint16_t held);
    void Close();
    void Click(const menu::desktop::PointerEvent &event, menu::Engine &engine, std::uint32_t now);
};
} // namespace gohan::features::menu_screen
