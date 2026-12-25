#pragma once
#ifdef GOHAN_DEV
#include "game/field_orbit_rules.hpp"

// 屋外のカメラを、プレイヤーを中心に回す・傾ける・寄せる。地面を平らにしている間は、見かけの角も直す。
// ゲームが見ている所・角・向き・距離から目の位置を作る直前に、角・向き・距離だけを替える。全部ゲームのスレッドから呼ぶ。
namespace gohan::game::field_orbit {
void Wire();
void Enable(bool on);
void SetInput(const Input &); // 次のカメラの更新で使う
void SetStraight(bool on);    // 地面を平らにしている
// カメラを替えているか。描く範囲と空の大きさを合わせるのに使う。
bool Active();
struct Views { Pose now, original; float ground = 0, at_y = 0; }; // original: ゲームの元の値（丸みを直す前）
bool Read(Views &out); // 屋外でない・まだ 1 度も更新していない時は false
void Shutdown();
} // namespace gohan::game::field_orbit
#endif
