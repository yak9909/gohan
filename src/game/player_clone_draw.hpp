#pragma once
#include "game/clone_math.hpp"
#include "game/patch_set.hpp"

// 複製を描き足す所。Scene を描き終えた直後に、専用のカメラ・光で描いて、触った物を全部戻す。
namespace gohan::game::player_clone::draw {
struct Parts { // 描く物の入れ物（+4 にノード）。先頭は体
    static constexpr unsigned Max = 17;
    void *holder[Max]{};
    unsigned count = 0;
    void Add(void *value) { if (count < Max) holder[count++] = value; }
};
Result Wire();
void Publish(const Parts &, const clone_math::Pose &, const clone_math::Light &, unsigned alpha); // このフレームで描く物
void Clear();
bool LensReady(); // 世界のカメラの投影を 1 度でも読めた
void Shutdown();  // ゲームを止めて呼ぶ
} // namespace gohan::game::player_clone::draw
