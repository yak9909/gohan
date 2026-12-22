#pragma once
#include "game/style.hpp"

// 自分のプレイヤーの見た目（髪型・髪の色・目の形・目の色・肌）。ゲームのスレッドから。
namespace gohan::game::style {
// 今の見た目と性別。寝癖など、画面に無い物は -1。プレイヤーがいなければ false。
bool ReadLook(Choice &look, bool &girl);
// 選んだ物だけを書き、その場のプレイヤーへ反映する。目の形は、体を作り直す時（建物の出入りなど）に変わる。
bool ApplyLook(const Choice &choice);
} // namespace gohan::game::style
