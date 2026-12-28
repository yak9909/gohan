#pragma once
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"
#include <cstdint>

namespace gohan::game::map_players {
Result Wire();
Result Set(bool enabled);
bool Active();
void Shutdown();
// 地図の表示側が、純正の本人の印の再生直後に呼ぶ。node は実際の投影・切り抜きを持つ写しでよい。
void Replay(std::uintptr_t part, const generated::SsysMaLayoutNode &node);
// 本人の印が作られない種類の地図。地図本体の再生直後にだけ呼ぶ。
void ReplayMap(std::uintptr_t part, const generated::SsysMaLayoutNode &node);
} // namespace gohan::game::map_players
