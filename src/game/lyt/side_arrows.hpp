#pragma once
#include "game/lyt/scroll_bar.hpp"

// 何かの左右に置く矢印 2 つ。ゲームの共通のスクロールバーの矢印を、左右に向けた物。
namespace gohan::game::lyt {
class SideArrows {
  public:
    // 毎フレーム。(x, y) は間の中心（レイアウトの座標）。初めて出す時に読み込んで組み、出すのをやめて数フレーム後に返す。
    // pressed: 押している矢印（-1 = 左、1 = 右、0 = 無し）。
    void Step(bool shown, float x, float y, int pressed, float distance, std::uint8_t priority);
    bool Ready() const { return bar_.Ready(); }
    void Detach() { bar_.Detach(); }
  private:
    static constexpr unsigned RetireFrames = 3;
    Arc arc_;
    ScrollBar bar_;
    unsigned idle_ = 0;
    bool held_ = false, loading_ = false, failed_ = false;
};
} // namespace gohan::game::lyt
