#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

// ドロップ方法・ドロップアニメ。設定を除き、全部ゲームのスレッドから呼ぶ。
namespace gohan::game::drop {
bool Wire();
void Shutdown();
void Step(); // 毎フレーム
// 値は spec/menu.toml の選択肢の番号。
void SetMethod(int value);
void SetAnim(int value);
void SetOnline(int value);
// ゲームの「落とす」で足元へ置く。次を受け付けられない間・置ける所が無い時は false。
bool AtFeet(std::uint16_t item);
// マップエディター: 方法が「ふつう」の時・屋外でない時は false（呼び手がいつもどおり置く）。
bool Place(int x, int y, std::uint16_t item);
bool Planned(int x, int y, std::uint32_t &value); // 頼んだが、まだマスに入っていない品
void Forget(int x, int y);                        // 頼んだ物を取り消す（まだ始めていない分だけ）
} // namespace gohan::game::drop
