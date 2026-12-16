#pragma once
#include "game/choice_window.hpp"
#include "game/patch_set.hpp"

// 模様替えの画面で、家具の絵を動かさずに長押しすると「複製／やめる」を出し、同じ家具を近くの空きへ出す。
// 家具リストの項目が ON の間だけ効く。Wire・Shutdown 以外はゲームのスレッドから。
namespace gohan::game::room_copy {
struct Input {
    bool others = false; // メニューなど、ほかの画面が入力を使っている
    ChoiceWindow::Keys keys;
    bool touching = false; // 遮断前の値。画素
    int x = 0, y = 0;
};
Result Wire(); // 使う関数の照合だけ
// 毎フレーム。複製を置けなかったフレームだけ false。
bool Step(const Input &);
bool Choosing(); // 窓が出ている。ゲームの入力を全部止める
void Cancel();   // 決めた後の、置くのを待っている分を取り消す
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::room_copy
