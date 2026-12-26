#pragma once

// ラジアルメニューの絵。上画面の真ん中に、ゲームの絵より手前で出す。開発版だけ。ゲームのスレッドから。
namespace gohan::game::radial_board {
enum class State { Idle, Shown, Leaving, Failed };
struct View {
    int selected = -1;  // 上から時計回りの番号
    float x = 0, y = 0; // クロスヘアー。真ん中からボタンの中心までが 1、上が正
};
// 毎フレーム。live の間だけ出す。
void Step(bool live, const View &view);
State Now(); // Failed: 出せなかった（live をやめると Idle に戻る）
void Shutdown();
} // namespace gohan::game::radial_board
