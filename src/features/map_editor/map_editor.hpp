#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// マップエディター（アイテム > ドロップ > マップエディター。group = editor の画面）。
// 村の屋外で、下画面に模様替えの画面と同じ見た目の 7×7 の盤面を出し、村のアイテムを置く・消す・選ぶ。
// 上画面はカメラが盤面の中心を映し、カーソル・印・色付けを重ねる。プレイヤーは動けない。
namespace gohan::features::map_editor {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::map_editor
