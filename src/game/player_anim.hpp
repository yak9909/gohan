#pragma once
#include "game/patch_set.hpp"
#include "game/player_anim_rules.hpp"

// 自分のプレイヤーの体のアニメを、始まる時に記録し、番号ごとに速さを変える。開発版だけ。ゲームのスレッドから呼ぶ。
namespace gohan::game::player_anim {
Result Wire();
void Shutdown();
const History &Recent();
const char *Name(std::uint16_t id); // axe_swing1 など。無ければ空
const Rule *Find(std::uint16_t id);
bool Set(const Rule &rule);
bool Remove(std::uint16_t id);
void Clear();
std::size_t Size();
void QuickToolsOn(bool on); // 番号ごとの設定より優先する
bool QuickToolsActive();
} // namespace gohan::game::player_anim
