#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: 持ち物のモデルを、SD の gohan/common/models/ にある「番号.bcres」に替える。
namespace gohan::features::item_model {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::item_model
#endif
