#pragma once
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"

// 「捨てるものをえらぶ」: ゲームの複数選択の画面（どれを捨てる？）を持ち物から開き、選んだ枠を返す。
// 持ち物から選ぶ画面へ移って戻る動きは、包装紙を使う時のゲームの流れをそのまま使う。全部ゲームのスレッドから呼ぶ。
namespace gohan::game::pocket_discard {
bool Wire();
// 持ち物の画面が入力を待っている時に呼ぶ。始まれば true。
bool Start(generated::BsMenuItem *screen);
bool Busy();
// 毎フレーム。選び終えて持ち物へ戻ったら、捨てる枠を返す（1 度だけ）。無ければ 0。
std::uint16_t Step();
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::pocket_discard
