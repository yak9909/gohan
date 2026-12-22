#pragma once

// 自分の見た目を通信相手へ伝える。セーブに書いた後に頼む。通信していなければ何もしない。ゲームのスレッドから。
namespace gohan::game::look_sync {
void Request(bool eye_shape); // eye_shape: 目の形も変わった
void Step();                  // 毎フレーム
} // namespace gohan::game::look_sync
