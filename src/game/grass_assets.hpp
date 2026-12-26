#pragma once
#include "game/terrain_rules.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// しばふエディターが使う絵を集める。Load は作業のスレッドで呼ぶ（ファイルだけを触る）。
namespace gohan::game::grass {
struct Assets {
    terrain::Map map{};                            // 今の村の区画。呼ぶ前にゲームのスレッドで入れる
    std::array<std::string, terrain::Cells> names; // その区画の名前（grd_…）。同上
    std::vector<std::uint8_t> archive;             // 画面の絵
    std::uint32_t town = 0, cells = 0, brush = 0;  // archive の中の、直接貼る絵の場所（村・草の表・ブラシの枠）
    const char *failure = nullptr;                 // だめだった理由
};
void Load(Assets &assets);
} // namespace gohan::game::grass
