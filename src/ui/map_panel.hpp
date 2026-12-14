#pragma once
#include "game/map_board.hpp"
#include "ui/bottom_screen_panel.hpp"

// マップエディターの下画面（盤面）。下画面の借り方・出入り・描くのをやめてから壊すまでの待ちは BottomScreenPanel に任せる。
// 開く・閉じる・盤面への指示は、エディターがゲームのスレッドから行う。Step は native_panels がゲームのフレームで回す。
namespace gohan::ui {
class MapPanel {
  public:
    static constexpr std::uint32_t Owner = 8; // 下画面の貸し出しの持ち主のビット（片付けの番号は 3）
    MapPanel() : panel_(board_, Owner) {}
    void Open() { panel_.Request(true); }
    void Close() { panel_.Request(false); }
    void Stop() { panel_.Stop(); }
    bool Drained() const { return panel_.Drained(); }
    bool Cleanup() { Close(); return Drained(); }
    bool Visible() const { return panel_.Visible(); }
    game::MapBoard &Board() { return board_; }
    void Step(const LeaseStatus &status) { panel_.Step(status); }
  private:
    game::MapBoard board_;
    BottomScreenPanel panel_;
};
} // namespace gohan::ui
