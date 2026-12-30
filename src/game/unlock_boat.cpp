#include "game/unlock_boat.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"

namespace gohan::game::unlock_boat {
namespace {
static_assert(BoatOffset < sizeof(generated::AcnlPlayerSave));
bool ready = false;
// 会話フラグ書込みの番号対応と純正の出現・認知判定。
constexpr CodeCheck Checks[] = {
    {0x005D84AC, 16, 0x9A7D1256}, {0x001E2920, 28, 0x27243AF4},
    {0x001E29C8, 4, 0xA723EB55}, {0x001E30C0, 20, 0xADB0C0A0},
    {0x001E2B34, 4, 0xA0343B1D}, {0x001E3834, 20, 0x3BEBD97B},
    {0x001B5D6C, 20, 0xCD098A3B}, {0x00694E50, 68, 0xDFB5DAD7},
};
} // namespace
bool Wire() { return ready = save_unlock::VerifyOwner() && VerifyNative(Checks); }
void Shutdown() { ready = false; }
Owner Capture() { return ready ? save_unlock::Current() : Owner{}; }
Result Unlock(const Owner &owner) {
    if (!ready) return Result::Unsupported;
    save_unlock::NativeMemory memory;
    return save_unlock::Apply(owner, Edits(owner), memory, [] { return save_unlock::Current(save_unlock::Phase::Commit); });
}
} // namespace gohan::game::unlock_boat
