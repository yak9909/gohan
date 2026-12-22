#pragma once
#ifdef GOHAN_DEV
#include "menu/binding.hpp"
#include <span>

// 開発用: メモリの借り方の試験。結果は通知と SD の gohan/common/memory_test.txt に出す。
namespace gohan::features::memory_dev {
std::span<const menu::Bound> Bindings();
}
#endif
