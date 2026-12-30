#pragma once
#include "game/terrain_marks.hpp"
#include "game/terrain_rules.hpp"
#include <cstdint>
#include <span>

// 村の区画の番号と、地図に付ける建物の印を読む。ゲームのスレッドから呼ぶ。
namespace gohan::game::terrain {
bool WireTown(); // 番地の照合。合わなければ何も読めない。何度呼んでもよい
std::uint16_t *SavedNumbers(); // セーブの中の番号。WireTown が通ってから
bool Read(Map &out);
const char *Name(std::uint16_t number); // モデルの名前。無ければ ""
std::uint8_t Kind(std::uint16_t number);
unsigned Marks(std::span<Mark> out); // 今の村の建物の印。ゲームの地図と同じ物を、入れた数だけ返す
} // namespace gohan::game::terrain
