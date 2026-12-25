#pragma once
#include "game/generated/api.hpp"
#include "game/pocket_select_rules.hpp"

// 持ち物の画面を開いたまま、枠に印を付けて選ぶ。印と音はゲームの部品の物。全部ゲームのスレッドから呼ぶ。
// 持ち物の画面の入力待ちのフックは pocket_trash が持ち、選んでいる間だけ Wait を代わりに呼ぶ。
namespace gohan::game::pocket_select {
bool Wire();
bool Ready(); // 持ち物の画面が入力を待っていて、選び始められる
bool Start(Mode mode);
Mode Now();
std::uint16_t Mask();
// 印を付けた枠（One）とその品。無ければ負・0。
int Slot();
std::uint16_t Item();
void Stop(); // 印を消して、普段の操作へ戻す
// 毎フレーム。画面が閉じ始めた・替わった時に、自分でやめる。
void Step();
// 以下は持ち物の画面のフックから。
bool Owns(const generated::BsMenuItem *screen);
int Wait(generated::BsMenuItem *screen);
void Forget(const generated::BsMenuItem *screen); // 画面が破棄される
void Shutdown();
} // namespace gohan::game::pocket_select
