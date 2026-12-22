#pragma once
#include "game/player_clone.hpp"
#include <cstdint>

// 上画面の吹き出しに立つ、自分の複製。選んでいる物を着けて見せる。作れなければ、出ないだけ。ゲームのスレッドから。
namespace gohan::features::hhd_style {
class Doll {
  public:
    void Open(const game::style::Choice &choice);
    void Close();
    void Turn(float slide, std::uint32_t now); // スライドパッドの横（-1〜1）
    bool ToggleHead();                         // 頭の小物を外す・着ける。外したら true
    // 開いている間、毎フレーム。shown: 吹き出しが出終わって、描いてよい
    void Step(const game::style::Choice &choice, bool shown);

  private:
    game::player_clone::Settings settings_;
    std::uint32_t turned_ = 0;
    unsigned fade_ = 0;
    bool entered_ = false; // メニューの 3D に切り替えた
};
} // namespace gohan::features::hhd_style
