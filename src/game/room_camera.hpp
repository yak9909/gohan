#pragma once
#include "game/patch_set.hpp"

// 家の中のカメラを、ハッピーホームデザイナーのように十字キーの押し続けで滑らかに動かす。
namespace gohan::game::room_camera {
// 起動時（ゲームを止めた間）に呼ぶ。フックはここでかけ、OFF の間は元の処理を通す。
Result Wire();
// 以下はゲームのスレッドから。OFF にすると、次のカメラの更新でゲームの段の値へ戻す。
void Enable(bool on);
struct Gate {
    bool menu_visible = false; // gohan のメニューが出ている。カメラを止める
    bool pad_blocked = false;  // スライドパッドをゲームへ渡していない（デスクトップのカーソルなどが使っている）
};
void SetGate(const Gate &);
// ゲームを止めた間に呼ぶ。動かしていたカメラを戻してフックを外す。
void Shutdown();
} // namespace gohan::game::room_camera
