#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: しばふエディター。村の地面の草の濃さを、下画面の地図に描いて変える。
namespace gohan::features::grass {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::grass
#endif
