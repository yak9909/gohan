#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

namespace gohan::features::field_touch {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
}
