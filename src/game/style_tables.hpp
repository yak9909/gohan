#pragma once
#include <cstdint>

// ハッピーホームデザイナーのキャラクリの画面の設計値: 当たり（下画面の画素）、材質の色、押した時の動き。
// 部品の名前は決まった形（e00〜e11 目の形、h00〜h27 髪の枠と番号、ec・sc・hc 色見本、b0・b1 ボタン）。
namespace gohan::game::style::tables {
inline constexpr unsigned EyeShapes = 12, EyeColors = 6, Skins = 8, HairColors = 16, HairCells = 8;
struct Rect {
    int left, top, right, bottom;
    constexpr bool Has(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
};
constexpr Rect EyeShapeRect(unsigned i) { const int x = 4 + 78 * int(i / 3), y = 14 + 44 * int(i % 3); return {x, y, x + 78, y + 38}; }
constexpr Rect HairRect(unsigned i) { const int x = 25 + 68 * int(i / 2), y = 8 + 69 * int(i % 2); return {x, y, x + 66, y + 66}; } // 中央の枠の時
constexpr Rect SwatchRect(unsigned column, int y) { const int x = 65 + 28 * int(column); return {x, y, x + 26, y + 26}; }
constexpr Rect EyeColorRect(unsigned i) { return SwatchRect(i, 149); }
constexpr Rect SkinRect(unsigned i) { return SwatchRect(i, 177); }
constexpr Rect HairColorRect(unsigned i) { return SwatchRect(i % 8, i < 8 ? 150 : 177); }
inline constexpr Rect ModeButton{7, 209, 123, 237}, DecideButton{197, 209, 313, 237};
inline constexpr Rect PageArea{-1, -1, 321, 153}, PagePrevious{-1, -1, 22, 153}, PageNext{298, -1, 321, 153};

// 材質の 2 色（黒い所・白い所）。不透明度は 0 と 255 で決まっている。
struct Rgb { std::uint8_t r, g, b; };
struct Paint { Rgb dark, light; };
inline constexpr Paint Normal{{255, 255, 255}, {255, 255, 255}};
inline constexpr Paint EyeSelected{{255, 70, 0}, {255, 35, 0}}, HairSelected{{255, 99, 0}, {255, 67, 0}}, SwatchSelected{{255, 120, 0}, {255, 60, 0}};
inline constexpr Rgb EyeColor[EyeColors] = {{0, 0, 0}, {176, 88, 56}, {56, 120, 96}, {80, 104, 112}, {56, 88, 176}, {32, 104, 176}}; // 2 色とも同じ
// 肌: 目の絵は (黒, light)、髪の絵は (dark, light)。
inline constexpr Paint Skin[Skins] = {
    {{241, 163, 117}, {255, 189, 148}}, {{240, 158, 108}, {248, 182, 141}}, {{225, 152, 107}, {240, 174, 141}}, {{208, 138, 94}, {225, 159, 118}},
    {{192, 124, 82}, {209, 143, 102}},  {{176, 110, 70}, {193, 127, 86}},   {{158, 96, 58}, {177, 111, 70}},    {{138, 80, 45}, {161, 95, 54}},
};
inline constexpr Paint HairColor[HairColors] = {
    {{70, 40, 40}, {90, 57, 57}},    {{128, 70, 21}, {148, 90, 41}},  {{219, 68, 30}, {239, 90, 49}},    {{46, 145, 192}, {66, 165, 222}},
    {{230, 201, 103}, {255, 231, 123}}, {{120, 186, 79}, {140, 206, 99}}, {{219, 101, 120}, {239, 121, 140}}, {{225, 207, 182}, {245, 237, 212}},
    {{7, 7, 0}, {27, 27, 15}},       {{55, 0, 0}, {95, 6, 4}},        {{160, 0, 0}, {190, 12, 12}},      {{0, 6, 46}, {0, 16, 86}},
    {{202, 145, 0}, {222, 165, 17}}, {{0, 58, 17}, {0, 88, 37}},      {{149, 99, 170}, {169, 119, 190}}, {{105, 101, 70}, {125, 121, 90}},
};

// 押した時の動き。触れている間は沈んだ形のまま、決めたら decide を 1 フレームずつ。
struct Key { float frame, value, slope; };
struct Track {
    enum Target : std::uint8_t { Y, Turn, ScaleX, ScaleY, Shown } target;
    const char *pane;
    float touched; // 触れている間の値
    std::uint8_t count;
    Key decide[3];
};
struct Press { float frames; std::uint8_t count; Track tracks[4]; };
inline constexpr Press CellPress{3, 2, {
    {Track::Y, "N_Btn", -2, 3, {{0, -2, 2}, {1, 0, 2}, {1, 0, 0}}},
    {Track::ScaleY, "N_Btn", 1, 3, {{0, 1, 0}, {2, 0.92f, 0}, {3, 1, 0}}}}};
inline constexpr Press SwatchPress{3, 4, {
    {Track::Y, "N_Color", -2, 3, {{0, -2, 2}, {1, 0, 2}, {1, 0, 0}}},
    {Track::ScaleX, "N_Color", 1, 3, {{0, 1, 0}, {2, 1.04f, 0}, {3, 1, 0}}},
    {Track::ScaleY, "N_Color", 1, 3, {{0, 1, 0}, {2, 1.04f, 0}, {3, 1, 0}}},
    {Track::Shown, "P_Frame", 1, 1, {{0, 1, 0}}}}};
inline constexpr Press ButtonPress{8, 4, {
    {Track::ScaleX, "N_All", 1, 3, {{0, 1, 0}, {2, 1.04f, 0}, {5, 1, 0}}},
    {Track::ScaleY, "N_All", 1, 3, {{0, 1, 0}, {2, 1.04f, 0}, {5, 1, 0}}},
    {Track::Y, "N_Btn", -2, 3, {{0, -2, 2}, {1, 0, 2}, {1, 0, 0}}},
    {Track::Turn, "P_Btn", 180, 3, {{0, 180, 0}, {1, 180, 0}, {1, 0, 0}}}}};
inline float Evaluate(const Key *keys, unsigned count, float frame) { // 3 次の補間
    if (frame <= keys[0].frame) return keys[0].value;
    unsigned i = count - 1;
    while (i && keys[i].frame > frame) --i;
    if (i == count - 1) return keys[i].value;
    const float d = keys[i + 1].frame - keys[i].frame;
    if (d <= 0) return keys[i + 1].value;
    const float t = (frame - keys[i].frame) / d, t2 = t * t, t3 = t2 * t;
    return keys[i].value * (2 * t3 - 3 * t2 + 1) + keys[i + 1].value * (-2 * t3 + 3 * t2) +
           (keys[i].slope * (t3 - 2 * t2 + t) + keys[i + 1].slope * (t3 - t2)) * d;
}

// 下のボタンを押した時の色。触れている間は初めのコマ。決めた後は最後のコマのまま。
// Text は文字とその縁（T_Btn・TW_Btn）の両方。material なら材質の色、でなければペインの頂点の色。
struct ColorRow {
    enum Pane : std::uint8_t { Shape, Glow, Text } pane; // P_Btn・P_BtnFre・文字
    bool material;
    std::uint8_t index, value[9];
};
inline constexpr ColorRow ModeColors[] = {
    {ColorRow::Shape, true, 0, {255, 255, 255, 252, 245, 234, 222, 210, 200}},
    {ColorRow::Shape, true, 1, {205, 229, 244, 233, 204, 163, 116, 69, 28}},
    {ColorRow::Shape, true, 2, {95, 134, 158, 150, 129, 99, 64, 30, 0}},
    {ColorRow::Shape, true, 4, {255, 255, 255, 252, 245, 234, 222, 210, 200}},
    {ColorRow::Shape, true, 5, {230, 246, 255, 243, 213, 170, 120, 71, 28}},
    {ColorRow::Shape, true, 6, {150, 189, 213, 202, 174, 133, 87, 40, 0}},
    {ColorRow::Glow, true, 0, {255, 255, 255, 247, 226, 197, 163, 129, 100}},
    {ColorRow::Glow, true, 1, {120, 145, 160, 152, 130, 100, 65, 30, 0}},
    {ColorRow::Glow, true, 2, {0, 25, 40, 38, 33, 25, 16, 8, 0}},
    {ColorRow::Glow, true, 4, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Glow, true, 5, {210, 225, 234, 233, 230, 225, 220, 215, 210}},
    {ColorRow::Glow, true, 6, {166, 191, 206, 206, 205, 204, 202, 201, 200}},
    {ColorRow::Glow, true, 7, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Text, false, 0, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Text, false, 1, {70, 93, 116, 139, 163, 186, 209, 232, 255}},
    {ColorRow::Text, false, 2, {0, 32, 64, 96, 128, 159, 191, 223, 255}},
    {ColorRow::Text, false, 8, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Text, false, 9, {70, 93, 116, 139, 163, 186, 209, 232, 255}},
    {ColorRow::Text, false, 10, {0, 32, 64, 96, 128, 159, 191, 223, 255}},
};
inline constexpr ColorRow DecideColors[] = {
    {ColorRow::Shape, false, 8, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Shape, false, 9, {200, 224, 239, 237, 232, 224, 216, 207, 200}},
    {ColorRow::Shape, false, 10, {135, 174, 198, 195, 186, 174, 161, 147, 135}},
    {ColorRow::Shape, false, 12, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Shape, false, 13, {200, 224, 239, 237, 232, 224, 216, 207, 200}},
    {ColorRow::Shape, false, 14, {135, 174, 198, 195, 186, 174, 161, 147, 135}},
    {ColorRow::Shape, false, 16, {255, 255, 255, 255, 255, 255, 255, 255, 255}}, // 不透明度
    {ColorRow::Shape, true, 0, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Shape, true, 1, {205, 229, 244, 242, 237, 229, 221, 212, 205}},
    {ColorRow::Shape, true, 2, {95, 134, 158, 155, 146, 134, 121, 107, 95}},
    {ColorRow::Shape, true, 4, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Shape, true, 5, {230, 246, 255, 254, 250, 246, 240, 235, 230}},
    {ColorRow::Shape, true, 6, {150, 189, 213, 210, 201, 189, 176, 162, 150}},
    {ColorRow::Glow, false, 4, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Glow, false, 5, {225, 240, 249, 248, 245, 240, 235, 230, 225}},
    {ColorRow::Glow, false, 6, {180, 205, 220, 218, 213, 205, 196, 188, 180}},
    {ColorRow::Glow, false, 12, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Glow, false, 13, {210, 225, 234, 233, 230, 225, 220, 215, 210}},
    {ColorRow::Glow, false, 14, {180, 205, 220, 218, 213, 205, 196, 188, 180}},
    {ColorRow::Glow, true, 0, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Glow, true, 1, {120, 145, 160, 158, 153, 145, 136, 128, 120}},
    {ColorRow::Glow, true, 2, {0, 25, 40, 38, 33, 25, 16, 8, 0}},
    {ColorRow::Glow, true, 4, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Glow, true, 5, {210, 225, 234, 233, 230, 225, 220, 215, 210}},
    {ColorRow::Glow, true, 6, {166, 191, 206, 204, 199, 191, 182, 174, 166}},
    {ColorRow::Text, false, 0, {255, 255, 255, 255, 255, 255, 255, 255, 255}},
    {ColorRow::Text, false, 1, {70, 101, 132, 122, 111, 101, 91, 80, 70}},
    {ColorRow::Text, false, 2, {0, 31, 62, 52, 41, 31, 21, 10, 0}},
    {ColorRow::Text, false, 8, {185, 203, 221, 215, 209, 203, 197, 191, 185}},
    {ColorRow::Text, false, 9, {55, 86, 117, 107, 96, 86, 76, 65, 55}},
    {ColorRow::Text, false, 10, {0, 31, 62, 52, 41, 31, 21, 10, 0}},
};
} // namespace gohan::game::style::tables
