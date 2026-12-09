#pragma once
#include "core/input_block.hpp"
#include "menu/desktop_state.hpp"
#include "menu/engine.hpp"
#include "menu/pointer.hpp"
#include "ui/input/buttons.hpp"
#include "ui/renderer/renderer.hpp"

// デスクトップ型メニューの段 3: 下画面のタッチをゲームに渡さず、そのドラッグでカーソルを動かす。
// 下画面は借りない（ゲームの画面のまま。2026-12-09 利用者の指示）。上画面に窓とカーソルを描く。
// 開発版の入口から開く。窓の見た目は段 4 で仕上げる（今は簡単な形）。
// ゲームの描画スレッド（menu_screen の毎フレームの処理）だけが使う。
namespace gohan::features::menu_screen {
class DesktopSession {
  public:
    void RequestOpen() { open_requested_ = true; }
    bool Active() const { return active_; }
    // 1 フレーム。select は開閉の頼み（SELECT の押下はここでも pad から見る）。menu_busy は一覧・確認が開いている
    // （その間は開かない）。戻り値は SELECT を使ったか（一覧に渡さず、押されたままのボタンも無視させる）。
    bool Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy,
              const menu::Engine &engine);
    // 上画面に描く（Begin 済みの Canvas を渡す）。開いていない時は何も描かない。
    void DrawTop(ui::renderer::Canvas &canvas, const menu::Engine &engine) const;
    core::input_block::Claim Demand() const;

  private:
    bool active_ = false;
    bool open_requested_ = false;
    bool touch_armed_ = false; // 開いた時に触れていた指は、一度離すまで使わない
    std::uint16_t prev_held_ = 0;
    menu::desktop::Desktop desktop_;
    menu::desktop::Pointer pointer_;
    menu::desktop::Snapshot kept_{};
    bool has_kept_ = false;
    // 滑らかなスクロール: 窓ごとの表示の位置（画素）。十字で決めた行の位置へ毎フレーム近づける。
    struct Smooth { std::uint16_t id = 0; float px = 0; };
    Smooth smooth_[menu::desktop::kWindowCapacity]{};
    float ScrollPx(std::uint16_t id) const;
    void StepScroll();
    void Open(const menu::Engine &engine, std::uint16_t held);
    void Close();
    void Click(const menu::desktop::PointerEvent &event, const menu::Engine &engine);
};
} // namespace gohan::features::menu_screen
