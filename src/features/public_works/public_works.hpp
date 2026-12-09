#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 公共事業の操作（置く・消す・動かす・当たり判定の作り直し）。今は開発用の項目から試す。
namespace gohan::features::public_works {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::public_works
