#pragma once
#include "core/format.hpp"

// ゲームが止まった時に、記録を SD へ書き、上下の画面に知らせる。ゲームのメインのスレッドで起きた物だけ。
// ほかのスレッドの物は、今までどおり Luma の画面が出る。
namespace gohan::game::crash_screen {
// 起動の最初に呼ぶ。more は、記録に足す事（ON の項目など）を書く。本体を書き終えた後に呼び、そこでまた止まっても本体は残る。
void Install(void (*more)(core::TextWriter &));
} // namespace gohan::game::crash_screen
