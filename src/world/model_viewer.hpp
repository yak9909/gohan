#pragma once
#include "core/feature.hpp"
#include <array>
#include <cstdint>
#include <string>

// ゲームのモデルのファイル 1 つを、自分の足元に出す。開発用。ゲームのスレッドで使う。
namespace gohan::world::ModelViewer {
struct Model {
    std::string path;
    std::uint32_t bytes = 0;
    unsigned index = 0; // ファイルの中の番号
    bool operator==(const Model &) const = default;
};
struct Pose { float scale = 1; std::array<float, 3> offset{}; };
void Show(const Model &);
void Hide();
bool Shown();
void SetPose(const Pose &);
struct Status { unsigned stage = 0, failure = 0, models = 0; std::string name; };
Status Get();
const core::Feature &Feature();
} // namespace gohan::world::ModelViewer
