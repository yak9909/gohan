#include "game/ground_place.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include <CTRPluginFramework.hpp>

namespace gohan::game::ground_place {
namespace {
// 「この品を地面に置けるか」の判定。足元が落とし先になるか・選択の窓に「じめんにおく」が出るか・落とした後の分かれ道の、全部がこれを聞く。
// 品の種類の表で断られる品（ボツアイテムなど）だけを、置けると答え直す。
constexpr std::uintptr_t CanPlaceHere = 0x0026FDA8, CanPlant = 0x0026FD6C;
constexpr unsigned Outdoor = 4;
constexpr std::uint16_t EmptyItem = 0x7FFE;
bool active = false, ready = false;
__attribute__((noinline)) int Decide(void *window, const std::uint16_t *item, int slot_mark) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const int result = context.OriginalFunction<int>(window, item, slot_mark);
    // 枠に印のある品（包んだ物・頼まれ物）は、置くと印が消えて中身や頼み事が失われるので、断るままにする。
    if (result || !active || !item || slot_mark || (item[0] & 0x7FFF) == EmptyItem) return result;
    const int room = reinterpret_cast<int (*)()>(generated::Room_GetCurrentId_addr)();
    if (!reinterpret_cast<int (*)(unsigned, int)>(generated::Room_HasFlags_addr)(Outdoor, room)) return result;
    // 種や苗は、断られた後にゲームが植える。置けると答えると、植えられなくなる。
    return !reinterpret_cast<int (*)(void *, const std::uint16_t *)>(CanPlant)(window, item);
}
const HookSpec hooks[] = {{{CanPlaceHere, 32, 0x6EDC40BA}, reinterpret_cast<std::uintptr_t>(Decide), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace
bool Wire() {
    constexpr CodeCheck checks[] = {{CanPlant, 32, 0xA1F29080}};
    active = false;
    ready = VerifyNative(checks) && batch.Wire() == Result::Ok;
    return ready;
}
Result Set(bool on) {
    if (!ready) return Result::Unsupported;
    active = on;
    return Result::Ok;
}
bool IsActive() { return active; }
void Shutdown() {
    active = ready = false;
    batch.Shutdown();
}
} // namespace gohan::game::ground_place
