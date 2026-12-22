#pragma once
#ifdef GOHAN_DEV
#include "menu/binding.hpp"
#include <span>

// 開発用: 複製だけを出し、位置・大きさ・光を変えて見る。複製は 1 体なので、スタイル変更の画面を開いたら譲る。
namespace gohan::features::hhd_style::clone_tuning {
void Step(); // 毎フレーム、複製の Step の後
void Yield();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::hhd_style::clone_tuning
#endif
