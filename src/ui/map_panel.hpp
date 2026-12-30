#pragma once
#include "game/map_board.hpp"
#include "ui/owned_panel.hpp"

// マップエディターの下画面。
namespace gohan::ui {
class MapPanel : public OwnedPanel<game::map::Board, 1u << 3> {};
} // namespace gohan::ui
