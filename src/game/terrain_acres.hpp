#pragma once
#include "game/grass_town.hpp"
#include "game/romfs.hpp"
#include "game/terrain_rules.hpp"
#include <array>
#include <functional>
#include <string>

// 今の村の 42 区画の絵を読む。作業のスレッドで。
namespace gohan::game::terrain {
// names は区画の名前（grd_…）。put には、区画の列・行と絵を渡す。1 つでも読めない・put が false なら false。
bool EachAcre(romfs::Session &session, const Map &map, const std::array<std::string, Cells> &names, const std::function<bool(int, int, const grass::Picture &)> &put);
} // namespace gohan::game::terrain
