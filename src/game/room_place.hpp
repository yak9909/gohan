#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

// 模様替えの画面を開いたまま、家具を部屋へ出す・壁と床を貼り替える。全部（Wire 以外）ゲームのスレッドから。
namespace gohan::game::room_place {
Result Wire(); // 使う関数の照合だけ。フックは無い

// 毎フレーム呼ぶ。模様替えの間はプレイヤーの実体が隠れるので、入る直前の位置と向きを控えておく。
void TrackPlayer(bool enabled);
// 模様替えの画面が操作できる状態の間、毎フレーム呼ぶ。まだ使われていないチップの枠を数える。
void TrackChips();
void Forget(); // 画面が閉じた。チップの数え方と、待っている家具を忘れる

// 読み込みのヒープに、ゲームが使う分の余裕（合計・連続とも 128 KiB）が残っているか。
inline constexpr std::uint32_t HeapReserve = 0x20000;
bool HeapRoom();

// 家具をプレイヤーに近い空きマスへ出す。wall は壁掛け。置けない・満杯・チップの枠が無い時は false（何も出さない）。
// 出した家具の絵（チップ）は、家具の準備が済んでから Step が作る。
bool Place(std::uint16_t id, bool wall);
bool Busy(); // 出した家具のチップを待っている
void Step(); // 毎フレーム

// 今の部屋の壁か床を、自分で貼り替えられるか（自分の家で、貼り替えられる壁か床がある）。
bool SurfaceAvailable();
bool SetSurface(std::uint16_t id, bool floor);
} // namespace gohan::game::room_place
