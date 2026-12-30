#pragma once
#include <cstdint>

// マップエディターが村のマスを直に書き替えた事を、通信相手へ伝える。通信していなければ何もしない。ゲームのスレッドから。
namespace gohan::game::field_share {
bool Wire();
void Step(); // 毎フレーム。順に送る
void Clear();
unsigned SecondsLeft(); // 伝え終わるまでの、だいたいの秒数
bool Busy(); // まだ伝え終えていない。先に別の知らせを送ると、順番が入れ替わる
void Erased(int x, int y, std::uint32_t value, bool moving = false); // moving: 相手の画面では、まだ飛んでいる途中かもしれない
void Placed(int x, int y, std::uint32_t value);
} // namespace gohan::game::field_share
