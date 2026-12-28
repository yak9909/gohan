#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

namespace gohan::features::best_friend {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
void StopForExit();
} // namespace gohan::features::best_friend
