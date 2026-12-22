#pragma once
#include "core/request.hpp"
#include "menu/types.hpp"

// 別の機能の画面（mode）を開くよう、メニューへ頼む。次のフレームに、項目を選んだ時と同じ道で開く（開いていれば何もしない）。
namespace gohan::menu {
inline core::Request<u16> open_request;
template <class Id> bool PostOpen(Id item) { return open_request.TrySubmit(static_cast<u16>(item)); } // 前の頼みが残っていれば false
} // namespace gohan::menu
