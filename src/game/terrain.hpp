#pragma once
#include "game/terrain_live.hpp"
#include "game/terrain_marks.hpp"
#include "game/terrain_rules.hpp"
#include <span>
#include <string>

// 村の区画の番号を読む・替える。替えるのは、部屋を移る間に 1 回だけ（全部ゲームのスレッドから呼ぶ）。
namespace gohan::game::terrain {
enum class Refusal { None, NotInTown, Moving, Online, Saving, Unsupported, Refused };
bool Wire(); // 番地の照合。合わなければ何も使えない
bool Read(Map &out);
const char *Name(std::uint16_t number); // モデルの名前。無ければ ""
std::uint8_t Kind(std::uint16_t number);
bool PlayerCell(unsigned &cell);
unsigned Marks(std::span<Mark> out); // 今の村の建物の印。ゲームの地図と同じ物を、入れた数だけ返す
bool Town(std::array<std::uint8_t, Backup::IdentityBytes> &out); // 控えに付ける、村の印
// 名前（grd_…）ごとのモデルの大きさ。1 回でまとめて調べる。作業のスレッドで。無い物は 0。一覧を読めなければ false
bool ModelBytes(std::span<const std::string> names, std::span<std::uint32_t> out);
Refusal Ready();
// None なら始まった。sizes は map のモデルの大きさ。できる時は部屋にいるまま替え、できない時は部屋を読み直す。
Refusal Apply(const Map &map, std::span<const std::uint32_t, Cells> sizes);
// 部屋にいるまま替えられる時だけ替える。始まったら true。
bool ApplyLive(const Map &map, std::span<const std::uint32_t, Cells> sizes);
ReloadWhy LastReload(); // 最後に部屋を読み直した理由。その場で替えたなら None
Event Step();                  // 毎フレーム
bool Busy();
bool Changing(); // 部屋にいるまま替えている途中。プレイヤーを動かさない
void Shutdown();
} // namespace gohan::game::terrain
