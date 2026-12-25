#pragma once
#include "game/darc.hpp"
#include "game/romfs.hpp"
#include <string>
#include <vector>

// ゲームの画面の資源（arc）から、欲しい名前の絵だけを写す。作業のスレッドで。
namespace gohan::game::romfs {
// limit: 1 枚の大きさの上限。1 つでも無ければ false。
bool TakePictures(Session &session, const char *arc, const std::vector<std::string> &names, std::uint32_t limit, darc::Writer &out);
} // namespace gohan::game::romfs
