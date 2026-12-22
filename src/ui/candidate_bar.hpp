#pragma once
#include "ui/renderer/renderer.hpp"
#include <span>
#include <string_view>

// 下画面の漢字変換の候補欄（キーボードのすぐ上の 1 行）。文字は必ずゲームの書体で描く。
// 機能は Show で頼むだけ。描くのは下画面の器を持つメニューの画面（描画の器を増やさない）。全部ゲームのスレッド。
namespace gohan::ui::candidate_bar {
struct Cell {
    float x = 0, width = 0;     // 画面での左端と幅（余白を含む）
    std::u16string_view text;   // Hide か次の Show まで有効な文字列
    float light = 0;            // 0 は地のまま、1 は選んだ物、1 より上は決めた直後（2 が最も濃い）
};
// 自前のキー。見た目は今のキー配列の空白のキー。
enum class Key { None, SelectAll, Left, Right };
struct KeyBox { int x = 0, y = 0, width = 0, height = 0; };
KeyBox KeyPlace(Key key);
// 下画面の位置（開閉のずれを引いた物）にあるキー。
Key KeyAt(int x, int y);
struct View {
    int shift = 0;              // キーボードの開閉のずれ
    bool panel = false;         // 行の地と縁も描く（ゲームの背面を伸ばせていない時）
    bool busy = false;          // 「変換中」を出す
    bool more_left = false, more_right = false;
    Key pressed = Key::None;    // 押している見た目にするキー
    bool all_selected = false;  // 「全選択」を「解除」にする
    bool pictures = false;      // ゲームのキーの絵を描ける
    std::span<const Cell> cells; // 欄に一部でも掛かる候補。Hide か次の Show まで有効
};
inline constexpr unsigned TextScale = game::lyt::GameFontScaleUnit * 18 / 25; // 0.72 倍
void Show(const View &view);
void Hide();
bool Visible();
void Draw(renderer::Canvas &bottom);
// 候補の文字の幅（切り上げない）。書体を借りられなければ 0。
float TextWidth(std::u16string_view text);
// 全部の字をゲームが自前の字形で描ける。
bool Drawable(std::u16string_view text);
} // namespace gohan::ui::candidate_bar
