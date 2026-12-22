#pragma once
#include "game/style_screen.hpp"
#include "ui/owned_panel.hpp"

// スタイル変更の画面（下画面と、上画面の吹き出し）。
namespace gohan::ui {
class StylePanel : public OwnedPanel<game::style::Screen, 1u << 6> {
  public:
    void Open() { Content().Open(); OwnedPanel::Open(); }
};
} // namespace gohan::ui
