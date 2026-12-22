#pragma once
#include "game/clone_math.hpp"
#include "game/patch_set.hpp"
#include "game/style.hpp"

// 自分のプレイヤーの複製を、上画面の決まった所に固定して描く。見た目は複製だけ変えられる。
// ゲーム自身の作成と片付けの関数で体をもう 1 つ作り、Scene を描き終えた所で、専用のカメラと光で描き足す。
namespace gohan::game::player_clone {
struct Settings {
    style::Choice look;     // -1 の物は本人と同じ
    bool hide_head = false; // 帽子と顔の飾りを外して見せる
    clone_math::Pose pose;
    clone_math::Light light{};
    unsigned alpha = 255;   // 0 = 描かない
};
Result Wire(); // 起動時（ゲームを止めた間）。描き終えた所のフック 1 本
// 以下はゲームのスレッドから。
void Show(); // 作り始める。作れなければ出ないだけ
void Hide(); // 片付け始める
void Set(const Settings &);
struct Condition { unsigned stage = 0; bool wanted = false, failed = false; }; // stage: なし・作成中・表示中・片付け中・作れない
Condition Now();
bool Ready(); // 体ができていて、描ける
void Step();  // 毎フレーム。Hide の後も、借りた枠を返し終えるまで続く
// 上画面の 2D より手前に描くため、ゲームを「メニューの 3D」にする・戻す。ほかの画面が使っていれば false。
bool EnterMenuScene();
void LeaveMenuScene();
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::player_clone
