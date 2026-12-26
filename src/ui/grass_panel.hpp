#pragma once
#include "game/grass_board.hpp"
#include "ui/owned_panel.hpp"

// しばふエディターの下画面（開発版だけ）。
namespace gohan::ui {
class GrassPanel : public OwnedPanel<game::grass::Board, 1u << 9> {};
} // namespace gohan::ui
