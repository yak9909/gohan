#pragma once
#include <cstdint>

// 家の中でだけ読み込まれる、ゲームの動的モジュール（模様替えの画面など）。読み込む場所は毎回変わる。
namespace gohan::game::indoor_module {
// モジュールの先頭。読み込まれていない・知っている版と違う時は 0。ゲームのスレッドから。
std::uintptr_t Base();
// 模様替えの画面が出ている（入場・操作中・共通ボタンの出入り。退場の途中は含まない）。
bool EditorOpen();
} // namespace gohan::game::indoor_module
