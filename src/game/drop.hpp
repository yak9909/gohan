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
// 0〜FFFF: 品の上位16ビットを指定する。10000 は指定なし（元の flags を保つ）。
constexpr int NoFlags = 0x10000;
constexpr bool FlagsSpecified(int value) { return value >= 0 && value < NoFlags; }
constexpr std::uint16_t ItemFlags(std::uint32_t value) { return std::uint16_t(value >> 16); }
constexpr std::uint32_t ItemValue(std::uint16_t item, int flags) {
    return std::uint32_t(item) | (FlagsSpecified(flags) && (item & 0x7FFF) != 0x7FFE ? std::uint32_t(flags) << 16 : 0u);
}
void SetFlags(int value);
int Flags();
void SetUnlimited(bool on); // 開発用: 置き場の空きを見ずに、続けて行う（止まる原因を調べる時だけ）
bool Unlimited();
// ゲームの「落とす」で足元へ置く。次を受け付けられない間・置ける所が無い時は false。
bool AtFeet(std::uint16_t item);
bool Droppable(std::uint16_t item); // 無い番号・モデルの無い物は false（落とすとゲームが止まる）。空（0x7FFE）は、マスを空にする
bool Auto(std::uint16_t item, bool rush); // AtFeet を続けて呼ぶ時。演出の置き場が空くのを待つ。rush でなければ、前のアニメが終わるのも待つ
bool SetOverlap(bool on);           // 物のあるマスにも置けるようにする。使えなければ false
bool Overlap();
bool SetAlone(bool on);             // 通信中、ホストの返事を待たずに置く・植える・埋める・掘る。使えなければ false
bool Alone();
// マップエディター: 方法が「ふつう」の時・屋外でない時は false（呼び手がいつもどおり置く）。
bool Place(int x, int y, std::uint16_t item, int flags);
bool Planned(int x, int y, std::uint32_t &value); // 頼んだが、まだマスに入っていない品
bool UnderTree(int x, int y);                     // 「木から落とす」の木を出しているだけのマス。Planned の品は、元からある物
bool Forget(int x, int y);                        // マスを直に書き替える・消す前に呼ぶ。待っている物を取り消し、動いている途中の物はすぐ終わらせる（終わらせたら true）
} // namespace gohan::game::drop
