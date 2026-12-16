#pragma once
#include "game/patch_set.hpp"

// 模様替えの画面の左下のゴミ箱。掴んだ家具を重ねて離すと、その家具を消す。Wire・Shutdown 以外はゲームのスレッドから。
namespace gohan::game::room_trash {
struct Input {
    bool touching = false;
    int x = 0, y = 0;         // 下画面の画素
    bool finger_down = false; // ゲームへ渡す前の入力で、指が触れている
    bool menu_visible = false;
};
Result Wire(); // 使う関数の照合だけ。フックは無い
void Enable(bool on);
// 毎フレーム。部品を組めなかった初めてのフレームだけ true（少し後に組み直す）。
bool Step(const Input &);
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::room_trash
