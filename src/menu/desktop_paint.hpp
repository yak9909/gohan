#pragma once
#include "menu/desktop_layout.hpp"
#include "menu/engine.hpp"
#include "menu/surface.hpp"

// デスクトップ型メニューの見た目（docs/design/desktop.md 第 4 節、見本 B）。
// 窓・root のアイコン・詳細の行・状態行・タスクバーを Surface に描く。配置は desktop_layout と同じ値を使う。
namespace gohan::menu::desktop {
struct PaintInput {
    const Desktop *desktop = nullptr;
    const Engine *engine = nullptr;
    u16 root = kNoItem;    // root の窓のフォルダの値
    const char *root_name = "GOHAN";
    int cursor_x = 0, cursor_y = 0;
    Hit hover{};
};
// 背面の窓から順に描き、タスクバー、カーソルの順に重ねる。taskbar にボタンの位置を書く。
void Paint(Surface &surface, const PaintInput &input, TaskbarLayout &taskbar);
} // namespace gohan::menu::desktop
