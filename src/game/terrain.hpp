#pragma once
#include "game/terrain_rules.hpp"
#include <string>

// 村の区画の番号を読む・替える。替えるのは、部屋を移る間に 1 回だけ（全部ゲームのスレッドから呼ぶ）。
namespace gohan::game::terrain {
enum class Refusal { None, NotInTown, Moving, Online, Saving, Unsupported, Refused };
bool Wire(); // 番地の照合。合わなければ何も使えない
bool Read(Map &out);
const char *Name(std::uint16_t number); // モデルの名前。無ければ ""
std::uint8_t Kind(std::uint16_t number);
bool HasBuilding(unsigned cell);
bool PlayerCell(unsigned &cell);
bool Town(std::array<std::uint8_t, Backup::IdentityBytes> &out); // 控えに付ける、村の印
std::string ModelPath(std::uint16_t number);
std::uint32_t ModelBytes(const char *path); // 作業のスレッドで。読めなければ 0
Refusal Ready();
Refusal Apply(const Map &map); // None なら始まった
Event Step();                  // 毎フレーム
bool Busy();
} // namespace gohan::game::terrain
