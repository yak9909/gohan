#pragma once
#include "menu/desktop_context.hpp"
#include "menu/desktop_dialog.hpp"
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
    const ContextMenu *context = nullptr; // 開いていれば窓の上に描き、対象の行を白 α30 で残す
    const char *tooltip = nullptr;        // 説明の吹き出し（カーソルの近く）
    bool modal = false;                   // 入力の枠・確認が出ている（ホバーの光を消す）
    const InputDialog *dialog = nullptr;  // 入力の窓（窓・タスクバーの上、カーソルの下に描く）
};
// 窓の場所の中身（out に capacity 個まで、返り値は数）。root には一覧の根の項目の後ろに「設定」のフォルダを足す。
std::size_t FolderChildren(const Engine &engine, u16 place, u16 root, u16 *out, std::size_t capacity);
// 背面の窓から順に描き、タスクバー、カーソルの順に重ねる。taskbar にボタンの位置を書く。
void Paint(Surface &surface, const PaintInput &input, TaskbarLayout &taskbar);
} // namespace gohan::menu::desktop
