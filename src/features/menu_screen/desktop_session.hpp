#pragma once
#include "core/input_block.hpp"
#include "menu/desktop_state.hpp"
#include "menu/engine.hpp"
#include "menu/pointer.hpp"
#include "ui/input/buttons.hpp"
#include "ui/renderer/renderer.hpp"

// デスクトップ型メニューの段 3（docs/design/desktop.md 第 8 節）: 下画面を借りてタッチパッドにし、
// 上画面に窓とカーソルを描く。開発版の入口から開く。窓の見た目は段 4 で仕上げる（今は簡単な形）。
// ゲームの描画スレッド（menu_screen の毎フレームの処理）だけが使う。
namespace gohan::features::menu_screen {
class DesktopSession {
  public:
    // 下画面の貸し出しの利用者のビット（ui::native_panels が後片付けを登録する）。
    static constexpr std::uint32_t kLeaseOwner = 1u << 3;
    enum class Stage : std::uint8_t { Idle, Leasing, Active, Closing };

    void RequestOpen() { open_requested_ = true; }
    bool Active() const { return stage_ != Stage::Idle; }
    Stage CurrentStage() const { return stage_; }
    // 1 フレーム。select は SELECT の押下（開閉）。menu_busy は一覧・確認が開いている（その間は開かない）。
    // 戻り値は SELECT を使ったか（一覧に渡さない）。
    bool Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy,
              const menu::Engine &engine);
    // 上画面・下画面に描く（Begin 済みの Canvas を渡す）。Active でない時は何も描かない。
    void DrawTop(ui::renderer::Canvas &canvas, const menu::Engine &engine) const;
    void DrawBottom(ui::renderer::Canvas &canvas) const;
    // 下画面を描くか（Closing では空の画面を確定して返す）。
    bool WantsBottom() const { return stage_ == Stage::Active; }
    // 空の下画面を確定できた（閉じる時に呼ぶ）。資源を返して Idle に戻す。
    void BottomCleared();
    core::input_block::Claim Demand() const;

  private:
    Stage stage_ = Stage::Idle;
    bool open_requested_ = false;
    bool touch_armed_ = false; // 開いた時に触れていた指は、一度離すまで使わない
    std::uint16_t prev_held_ = 0;
    menu::desktop::Desktop desktop_;
    menu::desktop::Pointer pointer_;
    menu::desktop::Snapshot kept_{};
    bool has_kept_ = false;
    void Open(const menu::Engine &engine);
    void Close();
    void Click(const menu::desktop::PointerEvent &event, const menu::Engine &engine);
};
} // namespace gohan::features::menu_screen
