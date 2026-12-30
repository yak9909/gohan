#include "game/badge.hpp"

namespace gohan::game::badge {
namespace {
// パロンチーノの出現条件と案内の入口だけを飛ばす。
// バッジの獲得条件、配布処理、他の訪問者の判定は変えない。
// ゲームが既に生成した住人は消さず、次の出現判定に適用する。
constexpr PatchWord words[] = {
    {0x0069BA44, 0xEA00005Eu, 0xF7F45EF7u}, // 次の訪問者の判定へ
    {0x0069A4A4, 0xEA000022u, 0xD61D41D3u}, // 案内判定で偽を返す
};
PatchSet patch(NativePatchMemory(), words);
} // namespace

Result Wire() { return IsSupportedTitle() ? patch.Wire() : Result::Unsupported; }
Result Set(bool on) { return patch.Set(on); }
bool IsApplied() { return patch.IsApplied(); }
void Shutdown() { patch.Shutdown(); }
} // namespace gohan::game::badge
