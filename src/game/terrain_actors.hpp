#pragma once
#include "game/terrain_rules.hpp"

// 部屋にいるまま地形を替えた時に、建物と、その周りの物（看板・椅子・人など）を新しい地面の高さへ動かす。
// 建物は、毎フレーム自分の位置から描く場所を作るので、位置の高さを直すだけで付いてくる。作った時の高さで作ってある物
// （画面に入るかを見る箱・丸い影）は、同じだけずらす。村の屋外で、ゲームのスレッドから呼ぶ。
namespace gohan::game::terrain::actors {
bool Wire();
void Before(const Map &now, const Map &map); // 地形を書く直前。今の地面の高さを控える
void After();                                // 書いた直後（同じフレーム）。差の分だけ動かす
} // namespace gohan::game::terrain::actors
