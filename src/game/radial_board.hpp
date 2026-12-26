#pragma once

// ラジアルメニューの絵。上画面の真ん中に、ゲームの絵より手前で出す。開発版だけ。ゲームのスレッドから。
namespace gohan::game::radial_board {
enum class State { Idle, Shown, Leaving, Failed };
// 毎フレーム。live の間だけ出す。selected は上から時計回りの番号、無ければ −1。
void Step(bool live, int selected);
State Now(); // Failed: 出せなかった（live をやめると Idle に戻る）
void Shutdown();
} // namespace gohan::game::radial_board
