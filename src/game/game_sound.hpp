#pragma once
#include <cstdint>

// ゲームの効果音（屋外でも読まれている組の音）。ゲームのスレッドから呼ぶ。
namespace gohan::game::sound {
void Play(std::uint32_t id);
// 位置で音程・定位が変わる鳴らし方（引く・動かす音）。鳴らせる状態でなければ普通に鳴らす。world_x は村の世界の x。
void PlayPitched(std::uint32_t id, float world_x);
} // namespace gohan::game::sound
