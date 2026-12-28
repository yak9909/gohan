#pragma once
#include "core/feature.hpp"
#include "menu/engine.hpp"
#include <span>

namespace gohan::features::island_sessions {
#ifdef GOHAN_DEV
// 停止ダンプまたはホスト検証から読む。実行中の別スレッドからは読まない。
struct FailureSnapshot {
    unsigned phase, reason, search_state, list_reason, room, rows, flags, frames;
};
extern FailureSnapshot island_entry_failure;
#endif
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
// 終了通知では新しい検索・画面要求を止め、フレームを待たずに片付ける。
void StopForExit();
} // namespace gohan::features::island_sessions
