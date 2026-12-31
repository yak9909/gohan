#pragma once
#include "game/patch_set.hpp"

// 地面の品の拾い方・拾ったボツアイテムの扱い・どこでも家具と明かり・島でのフレンド登録。
namespace gohan::game::field_touch {
enum class Pick : unsigned { Normal, Take, Discard, Clover, ShowOff, Count };
// 起動時（ゲームを止めた間）に呼ぶ。1 つが使えなくても、ほかは使える。どれも使えなければ false。
bool Wire();
void Shutdown();
// ゲームのスレッドから。
Result SetPick(Pick mode);
Result SetKeepHidden(bool on); // 拾ったボツアイテムを、そのままの番号で空いた枠に入れる
bool KeepHidden();
Result SetHouse(bool on); // 自分の家でなくても、家具を拾う・動かす、明かりを変える
bool House();
Result SetIslandFriend(bool on); // 島でも、村と同じフレンド登録の道に入る
bool IslandFriend();
} // namespace gohan::game::field_touch
