#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// ラジアルメニュー。上画面の真ん中に 4 つのエディターを丸く並べ、スライドパッドで動くクロスヘアーを合わせて開く。
namespace gohan::features::radial {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::radial
#endif
