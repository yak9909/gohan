#pragma once
#include "game/patch_set.hpp"
#include "game/room_interior_session.hpp"

// 自分の部屋の内装（家具・壁・床）を写し取り、別の内装へその場で置き直す。Wire・Shutdown 以外はゲームのスレッドから。
namespace gohan::game::room_interior {
Result Wire(); // 使う関数の照合だけ。フックは無い
// 始める。target は読み込む内装（Save は nullptr）。進行中なら false。
bool Start(Kind kind, const Snapshot *target);
bool Busy();
End Step(); // 毎フレーム
Ask TakeAsk();
void Answer(bool ok);
const Snapshot &Before(); // 変える前の内装（頼まれて SD へ書く中身）
unsigned Clipped();
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::room_interior
