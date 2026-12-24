#pragma once
#include "game/terrain_board.hpp"
#include "ui/owned_panel.hpp"

// 地形エディターの下画面（開発版だけ）。
namespace gohan::ui {
class TerrainPanel : public OwnedPanel<game::terrain::Board, 1u << 8> {};
} // namespace gohan::ui
