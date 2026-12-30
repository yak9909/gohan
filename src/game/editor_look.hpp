#pragma once
#include "game/lyt/arc_layout.hpp"
#include <cstdint>

// しばふ・マップエディターの下画面で同じ物を使う、部品の色と形。レイアウトの部品の名前は codegen の grass_layout.py の付け方に合わせる。
namespace gohan::game::editor {
using Colour = std::uint8_t[4];
void Paint(generated::NwLytPicture *picture, unsigned index, const Colour &colour); // 材質の index 番の色
void Paint(generated::NwLytPane *text, const Colour &top, const Colour &bottom);   // 字の色
void Text(lyt::ArcLayout &layout, const char *name, const char *text);
// 濃い茶色のボタンの色。Held = 橙（押されたまま・触れている）、Off = 使えない。
enum class Slab : std::uint8_t { Plain, Held, Off };
void Dark(lyt::ArcLayout &layout, const char *name, Slab look);
void Key(lyt::ArcLayout &layout, lyt::Arc &arc, const char *name, bool pressed);
// ゲームの共通のボタン。look: 0 = ふだん（水色）、1 = 選ばれている（橙）、2 = 押せない。
void Common(lyt::ArcLayout &layout, const char *name, unsigned look, bool pressed);
// 欄の中の画素 (x, y, w, h) に絵を置き、はみ出す所を切る。親は欄の中心。u, v, du, dv は絵の見せる範囲。
void Clip(generated::NwLytPicture *picture, float area_w, float area_h, float x, float y, float w, float h, float u, float v, float du, float dv);
} // namespace gohan::game::editor
