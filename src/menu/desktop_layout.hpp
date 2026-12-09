#pragma once
#include "menu/desktop_state.hpp"

// デスクトップの窓の中の配置（docs/design/desktop.md 第 4 節の寸法）。描く側（desktop_paint）と
// 当たり判定・スクロールの上限が同じ値を使う。描画や Engine を使わない。
namespace gohan::menu::desktop {
inline constexpr int kAddressHeight = 15;
inline constexpr int kContentTop = 1 + kTitleHeight + 1 + kAddressHeight + 1; // 窓の上端から中身まで
inline constexpr int kStatusHeight = 14;
inline constexpr int kRowPitch = 16, kRowHeight = 15, kRowsTop = 2;
inline constexpr int kIconColumns = 4, kIconCell = 38, kIconsTop = 4;
inline constexpr Rect kTaskbar{4, 218, 392, 18};
inline constexpr unsigned kTaskButtons = 1 + kWindowCapacity; // GOHAN と窓ごと

// 中身（項目の並ぶ所）の矩形。住所の行の下から状態行の上まで。
Rect ContentRect(const Rect &window);
// root の窓はアイコン、ほかは詳細の行。
int ContentHeight(bool icons, int count);
int MaxScroll(const Window &window, bool icons, int count);
// アイコンの 1 列の幅。
int IconColumnWidth(const Rect &window);
// (x, y) にある項目の番号（並びの通し）。無ければ -1（数の上限は呼び出し側で確かめる）。
int ItemAt(const Window &window, bool icons, int x, int y);
// (x, y) が項目の並ぶ範囲（最初の項目から最後の項目まで。項目の間の隙間を含む）の中か。
bool InItemArea(const Window &window, bool icons, int x, int y, int count);
// 住所の行の戻るボタン。
bool BackAt(const Window &window, int x, int y);

// タスクバーのボタン。描いた時の位置を残し、当たり判定に使う。id 0 は GOHAN（root を開く）。
struct TaskButton {
    u16 id = 0;
    Rect rect{};
};
struct TaskbarLayout {
    TaskButton buttons[kTaskButtons]{};
    unsigned count = 0;
    const TaskButton *At(int x, int y) const; // 無ければ nullptr
};
} // namespace gohan::menu::desktop
