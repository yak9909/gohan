#pragma once
#include "core/files.hpp"
#include "game/map_picture.hpp"
#include "game/terrain_rules.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// マップエディターが使う絵を集める。Load は作業のスレッドで呼ぶ（ファイルだけを触る）。
namespace gohan::game::map {
struct Assets {
    terrain::Map map{};                            // 今の村の区画。呼ぶ前にゲームのスレッドで入れる
    std::array<std::string, terrain::Cells> names; // その区画の名前（grd_…）。同上
    Town town;
    std::array<Sprite, Kinds> chips;
    core::files::Buffer hidden;                    // gohan が持つアイテムの絵。無くても使える
    std::vector<std::uint8_t> archive, group;      // 画面の絵と、範囲の枠のレイアウト
    std::uint32_t picture[2]{}, icons = 0;         // archive の中の、直接貼る絵の場所（地図 2 枚・アイテムの絵の並び）
    const char *failure = nullptr;                 // だめだった理由
};
void Load(Assets &assets);
} // namespace gohan::game::map
