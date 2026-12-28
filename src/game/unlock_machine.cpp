#include "game/unlock_machine.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"

namespace gohan::game::unlock_machine {
namespace {
static_assert(GreetingOffset < sizeof(generated::AcnlPlayerSave));
static_assert(MachineOffset < sizeof(generated::AcnlGardenSavePrefix));
bool ready = false;
// 会話フラグの基底・計数欄・本人の会話済み欄・村の装置欄と日次の解放判定。
constexpr CodeCheck Checks[] = {
    {0x005D84AC, 16, 0x9A7D1256}, {0x005D8470, 16, 0x0EB98FF0},
    {0x001E2920, 28, 0x27243AF4}, {0x001E2AFC, 4, 0x84384449},
    {0x001E3710, 20, 0x8D6B84D3}, {0x001E2B04, 4, 0x6EDC54CF},
    {0x001E373C, 20, 0x3B22FB4D}, {0x006F3990, 20, 0xF5D34137},
    {0x006F3A34, 4, 0xC2845887}, {0x006F3E24, 20, 0xF83C591F},
    {0x001E241C, 56, 0xE7EEF48F},
    {0x002FAF48, 28, 0x569C7A45}, {0x001EDA38, 116, 0x81CA4AC7},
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
} // namespace gohan::game::unlock_machine
