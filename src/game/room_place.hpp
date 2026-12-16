#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

// 模様替えの画面を開いたまま、家具を部屋へ出す・壁と床を貼り替える。全部（Wire 以外）ゲームのスレッドから。
namespace gohan::game::room_place {
Result Wire(); // 使う関数の照合だけ。フックは無い


// 読み込みのヒープに、ゲームが使う分の余裕（合計・連続とも 128 KiB）が残っているか。
inline constexpr std::uint32_t HeapReserve = 0x20000;
bool HeapRoom();

// 家具をプレイヤーに近い空きマスへ出す。wall は壁掛け。置けない・満杯・チップの枠が無い時は false（何も出さない）。
// 出した家具の絵（チップ）は、家具の準備が済んでから Step が作る。
bool Place(std::uint16_t id, bool wall);
// 同じ家具を、元のマス (x, z) に近い空きへ、同じ向きで出す。壁掛けは同じ向きの壁だけ。flags は向きの 2 ビットを除いた値。
bool PlaceCopy(std::uint16_t id, std::uint16_t flags, unsigned rotation, int x, int z);
bool Busy(); // 出した家具のチップを待っている
// 毎フレーム、使っていない間も呼ぶ。模様替えの間はプレイヤーの実体が隠れるので、入る直前の位置と向きを控える。
// チップは一度使うと片付いても使い直せないので、画面が開いてからの使った数も途切れずに数える。
void Step();

// 画面のチップを作り直した後に呼ぶ。次に操作を受け付けた時、使った数を数え直す。
void RecountChips();

// 自分の部屋の保存データ。通信中・ほかの人の部屋では 0。
std::uintptr_t OfflineRoomData();
bool HasBothSurfaces(); // 今の部屋のモデルに、貼り替えられる壁と床の両方がある
// 今の部屋の壁か床を、自分で貼り替えられるか（自分の家で、貼り替えられる壁か床がある）。
bool SurfaceAvailable();
bool SetSurface(std::uint16_t id, bool floor);
} // namespace gohan::game::room_place
