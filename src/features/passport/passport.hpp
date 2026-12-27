#pragma once
#include "core/feature.hpp"
namespace gohan::features::passport {
const core::Feature &Feature();
// CTRPFの終了通知: フレームを待たずソパカだけを停止する。
void StopForExit();
}
