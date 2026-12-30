#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>
namespace gohan::features::passport {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
// CTRPFの終了通知: フレームを待たずソパカだけを停止する。
void StopForExit();
}
