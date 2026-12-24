#pragma once
#include "game/terrain_fit.hpp"
#include <string>
#include <vector>

// 地形エディターが使う物を、ゲームの中から集める。Load は作業のスレッドで呼ぶ（ファイルだけを触る）。
namespace gohan::game::terrain {
struct Assets {
    std::vector<std::string> names;    // 番号ごとのモデルの名前（grd_…）。呼ぶ前にゲームのスレッドで入れる
    std::vector<Shape> shapes;         // 番号ごとの形
    std::vector<std::uint32_t> bytes;  // 番号ごとのモデルの大きさ
    std::vector<std::uint8_t> archive; // 画面の絵
    const char *failure = nullptr;     // だめだった理由
};
void Load(Assets &assets);
std::string PictureOf(const Assets &assets, std::uint16_t number); // 区画の絵の名前
} // namespace gohan::game::terrain
