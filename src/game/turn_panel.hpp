#pragma once
#include <cstdint>
#include <vector>

// モデルを選ぶカタログに重ねる物: 下画面の「まわす」のタブと暗幕、上画面の左下の文字。開発版だけ。
// LoadPictures 以外はゲームのスレッドから。
namespace gohan::game::turn_panel {
struct View {
    bool on = false;      // 回している: 暗幕を出し、タブを選んだ形にする
    bool pressed = false; // タブを押している
    const char *text = nullptr; // 左下の文字。無ければ nullptr（文字列そのものは、出している間は動かさない）
};
std::vector<std::uint8_t> LoadPictures(); // ゲームの絵を集める。作業のスレッドで。読めなければ空
void SetPictures(std::vector<std::uint8_t> pictures);
bool HitTab(int x, int y);
// 毎フレーム。live の間だけ出す。組むのは初めて live になった時（カタログが自分の分を借りた後）。
void Step(bool live, const View &view);
bool Ready(); // 出ている（文字も出せる）
bool Idle();  // 何も持っていない
void Shutdown();
} // namespace gohan::game::turn_panel
