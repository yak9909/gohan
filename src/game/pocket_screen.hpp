#pragma once
#include "game/generated/api.hpp"

namespace gohan::game {
// 開いている持ち物の画面（閉じていない物）。ゲームが登録する今の持ち物の画面を先に見て、
// 無ければ画面の一覧を 64 件までたどる（一覧の先頭が別のメニューの時がある）。無ければ nullptr。
generated::BsMenuItem *ActivePocketScreen();
} // namespace gohan::game
