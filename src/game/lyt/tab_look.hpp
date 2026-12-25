#pragma once
#include "game/lyt/arc_layout.hpp"

// 上から下がるタブの見た目。部品の名前は、番号 i の「tb・t・s・w・x・y」（レイアウトを作る道具の tab）。
namespace gohan::game::lyt {
// 選んだタブだけ、明るい地と縞・白いふち・濃い文字。押している間は、色はそのままで 2 画素下がる。colour = 色の組の番号。
void ShowTab(ArcLayout &layout, int i, int colour, bool on, bool pressed);
// 選んだタブの縞を流す。毎フレーム。time はフレーム数、w・h は縞を敷く大きさ。
void FlowTab(ArcLayout &layout, int i, unsigned time, float w, float h);
} // namespace gohan::game::lyt
