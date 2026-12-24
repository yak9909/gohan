#pragma once
#include "game/player_switch_rules.hpp"
#include <string>

// 今のプレイヤーを、村のほかの住人に替える。部屋の移動を 1 回はさむ。
namespace gohan::game::player_switch {
struct Resident { bool exists = false, current = false; std::string name; };
bool Wire();                    // 番地の照合。合わなければ何も使えない
Resident Read(unsigned index);
Reason Request(unsigned index); // None なら始まった
Event Step();                   // 毎フレーム
Reason Why();                   // Step が終わりを返した時の理由
Stage At();
} // namespace gohan::game::player_switch
