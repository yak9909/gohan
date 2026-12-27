#pragma once
#include "core/feature.hpp"
#include "menu/engine.hpp"
#include <span>

namespace gohan::features::pretendo {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::pretendo
