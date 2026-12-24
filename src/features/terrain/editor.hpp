#pragma once
#ifdef GOHAN_DEV
#include "menu/binding.hpp"

// 地形エディターの画面（下画面だけ）。
namespace gohan::features::terrain::editor {
bool Wire();
void Shutdown();
menu::Result Open();
bool Step();
void Close();
} // namespace gohan::features::terrain::editor
#endif
