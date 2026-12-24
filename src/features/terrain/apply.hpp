#pragma once
#ifdef GOHAN_DEV
#include "game/terrain.hpp"
#include "menu/binding.hpp"

// 控えを取り、大きさを確かめて、村に反映する。結果は通知で知らせる。
namespace gohan::features::terrain {
menu::Result ApplyMap(const game::terrain::Map &map);
const char *Text(game::terrain::Refusal why);
} // namespace gohan::features::terrain
#endif
