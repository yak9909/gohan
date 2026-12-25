#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 「ドロップアイテム」のアイテムを、持ち物の画面で 1 つ選んで決める。
namespace gohan::features::item_pick {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::item_pick
