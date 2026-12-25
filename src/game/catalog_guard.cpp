#include "game/catalog_guard.hpp"
#ifdef GOHAN_DEV
#include "game/generated/api.hpp"
#include "game/lyt/arc_layout.hpp"
#include "game/memory.hpp"

namespace gohan::game::catalog_guard {
namespace {
// プレイヤーは毎フレーム、「新しい行動を始めてよいか」の欄を見てから、A・B・Y・十字の行動を始める。
// 欄はゲームが書き直すので、読む所の答えだけを「いいえ」にする。いまの動作（立つなど）はそのまま続く。
const PatchWord words[] = {{0x00658EF4, 0xE3A00000, 0x77B770B2}}; // ldrb r0, [r0, #0x91f] → mov r0, #0
PatchSet player(NativePatchMemory(), words);

// 上画面の左下の時計とベルの窓。その中の、時計だけの部品。
constexpr unsigned ClockPane = 1760;
std::uintptr_t window = 0; // 隠した時の窓。作り直されたら、新しい窓は元から見えている
bool hidden = false;

generated::NwLytPane *Clock(std::uintptr_t &owner) {
    owner = reinterpret_cast<std::uintptr_t>(*reinterpret_cast<generated::g_BsTimeBelWindow_t *>(generated::g_BsTimeBelWindow_addr));
    if (!memory::IsHeapPointer(owner) || !memory::Readable(owner + ClockPane, 4)) return nullptr;
    auto *pane = *reinterpret_cast<generated::NwLytPane **>(owner + ClockPane);
    const auto at = reinterpret_cast<std::uintptr_t>(pane);
    return memory::IsHeapPointer(at) && memory::Readable(at, sizeof(*pane)) ? pane : nullptr;
}
void HideClock(bool on) {
    std::uintptr_t now = 0;
    auto *pane = Clock(now);
    if (on) {
        if (!pane) { hidden = false; return; }
        if (hidden && now != window) hidden = false;
        if (pane->flags & 1u) { hidden = true; window = now; lyt::SetVisible(pane, false); } // ゲームが出し直しても、また隠す
        return;
    }
    if (hidden && pane && now == window) lyt::SetVisible(pane, true); // 自分が隠した時だけ戻す
    hidden = false;
}
} // namespace

bool Wire() { return player.Wire() == Result::Ok; }
void Step(bool on) {
    if (on != player.IsApplied()) player.Set(on);
    if (on || hidden) HideClock(on);
}
void Shutdown() {
    if (hidden) HideClock(false);
    player.Shutdown();
}
} // namespace gohan::game::catalog_guard
#endif
