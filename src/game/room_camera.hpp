#pragma once
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"

// 家の中のカメラを、ハッピーホームデザイナーのように十字キーの押し続けで滑らかに動かす。
namespace gohan::game::room_camera {
// 起動時（ゲームを止めた間）に呼ぶ。フックはここでかけ、OFF の間は元の処理を通す。
Result Wire();
// 以下はゲームのスレッドから。OFF にすると、次のカメラの更新でゲームの段の値へ戻す。
void Enable(bool on);
struct Gate {
    bool menu_visible = false; // gohan のメニューが出ている・内装を替えている。カメラを止める
    bool list_open = false;    // 家具リストが開いている。ゲームの入力は止まるが、カメラは動かす
    std::uint32_t list_held = 0; // その間に押している十字キー（並びはゲームの入力と同じ）
    bool pad_blocked = false;  // スライドパッドをゲームへ渡していない（デスクトップのカーソルなどが使っている）
};
void SetGate(const Gate &);
// 屋外のカメラの更新のたびに呼ぶ物（屋外のカメラを回す機能）。同じ関数にフックは 1 本しかかけられないので、ここから渡す。
void SetOutdoor(void (*update)(generated::AcnlRoomCameraPrefix *));
// ゲームを止めた間に呼ぶ。動かしていたカメラを戻してフックを外す。
void Shutdown();
} // namespace gohan::game::room_camera
