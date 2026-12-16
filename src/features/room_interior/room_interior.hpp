#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

namespace gohan::features::room_interior {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::room_interior
