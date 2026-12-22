#pragma once
#include "game/map_board.hpp"
#include "ui/owned_panel.hpp"

// マップエディターの下画面（盤面）。
namespace gohan::ui {
class MapPanel : public OwnedPanel<game::MapBoard, 1u << 3> {
  public:
    void Open() { Content().ClearFailure(); OwnedPanel::Open(); }
    game::MapBoard &Board() { return Content(); } // 盤面への指示（ゲームのスレッドだけ）
};
} // namespace gohan::ui
