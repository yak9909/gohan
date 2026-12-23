#pragma once
#include "game/patch_set.hpp"
#include <array>

// 屋外の住民 1 人の動きを預かる（開発版だけ）。ゲームのスレッドから呼ぶ。
// 住民は自分のふるまいの表を毎フレーム引いて動く。その表を自前の物に向けるだけで、コードは書き換えない。
namespace gohan::game::villager {
enum class Event {
    None,
    Arrived, // 着いた
    NoPath,  // 道が無い
    Stuck,   // 途中で進めなくなった
    Lost,    // ゲームがふるまいを切り替えた（話しかけた時など）か、住民がいなくなった
};
Result Wire(); // 起動時に、使う関数を照合する
// 近くの住民を 1 人預かって立ち止まらせる / 普段の動きへ戻す。
Result Hold();
void Release();
bool Holding();
// 預かっている住民を、この位置のマスへ歩かせる。いなければ NotReady。
Result WalkTo(const std::array<float, 3> &position);
// 毎フレーム 1 回。起きた事を 1 回だけ返す。
Event Step();
void Shutdown(); // ゲームを止めた間に呼ぶ
} // namespace gohan::game::villager
