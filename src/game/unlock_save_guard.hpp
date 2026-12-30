#pragma once
#include "game/unlock_machine_boat_owner.hpp"
namespace gohan::game::unlock_save_guard {
using save_unlock::Phase;
using save_unlock::Refusal;
using save_unlock::ReasonText;
// 読取開始と画面復帰後の確定を別に検査する。各操作は保存先も個別に照合する。
bool Wire();
void Shutdown();
Refusal Check(Phase);
} // namespace gohan::game::unlock_save_guard
