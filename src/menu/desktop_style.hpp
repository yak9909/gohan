#pragma once
#include "menu/types.hpp"

// デスクトップの色と文字の置き方（docs/design/desktop.md 第 4 節の表）。窓・入力の窓で共有する。
namespace gohan::menu::desktop::style {
constexpr u32 Argb(unsigned a, unsigned r, unsigned g, unsigned b) { return a << 24 | r << 16 | g << 8 | b; }
// 色の不透明度だけを替える。
constexpr u32 WithAlpha(u32 color, unsigned a) { return Argb(a, color >> 16 & 255, color >> 8 & 255, color & 255); }
inline constexpr u32 kPanel = Argb(199, 0x18, 0x1A, 0x1D), kEdge = 0xFF20272Fu, kTitleBand = Argb(72, 0, 0, 0);
inline constexpr u32 kText = 0xFFD5DADFu, kSelText = 0xFFFBFDFDu, kSub = 0xFFA4A9AEu, kDisabled = 0xFF69727Au;
inline constexpr u32 kAccent = 0xFF189FFEu, kPending = 0xFFF2B84Bu, kHover = Argb(30, 255, 255, 255);
inline constexpr u32 kField = Argb(200, 0x0D, 0x14, 0x1C), kTaskTint = Argb(14, 255, 255, 255);
inline constexpr u32 kBar = Argb(199, 0x18, 0x1A, 0x1D);
inline constexpr int kTextDrop = 3; // 行の上端から字の上端まで（ゲームの書体 0.5625 倍、字面 9 画素を 15 の帯の中央に）
} // namespace gohan::menu::desktop::style
