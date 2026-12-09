#include "game/bottom_screen.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include "core/signal.hpp"
namespace gohan::game {
namespace {
using namespace generated;
#define CALL(name) reinterpret_cast<name##_t>(name##_addr)
template <class T> T &At(void *object, unsigned offset) {
    return *reinterpret_cast<T *>(static_cast<std::uint8_t *>(object) + offset);
}
template <class T> T &Global(std::uintptr_t address) { return *reinterpret_cast<T *>(address); }
void *Manager() { return Global<g_BsMenuMgr_t>(g_BsMenuMgr_addr); }
void *Tab(void *mgr) { return mgr ? At<void *>(mgr, 480) : nullptr; }
std::uint32_t &Flags() { return Global<std::uint32_t>(vc_MENU_FLAGS_addr); }

// タブの状態機械はタブの +20。状態の切り替えは (状態機械, 毎フレームの関数, 調整値) で表を引き、入口を呼ぶ。
constexpr unsigned TabStateMachine = 20;
core::Signal hold, parked;
bool holdWired = false;
void *TabMachine() {
    auto *tab = Tab(Manager());
    return tab ? static_cast<std::uint8_t *>(tab) + TabStateMachine : nullptr;
}
__attribute__((noinline)) void ChangeState(void *machine, std::uintptr_t calc, std::int32_t adjustor) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (machine && machine == TabMachine()) {
        // 地図同期タブ入場だけを待機へ替える。ほかの切り替えが来たら止めた印は消える。
        const bool redirect = hold.Get() && calc == BsMenuTab_MapSyncTabsInUpdate_addr && adjustor == 0;
        parked.Set(redirect);
        if (redirect) calc = BsMenuTab_WaitUpdate_addr;
    }
    context.OriginalFunction<void>(machine, calc, adjustor);
}
const HookSpec holdHooks[] = {{{TabChangeState_addr, TabChangeState_len, TabChangeState_crc32},
    reinterpret_cast<std::uintptr_t>(ChangeState), HookKind::Mitm}};
HookBatch holdBatch(NativeHookBackend(), holdHooks);
}
bool WireFieldReturnHold() {
    if (holdWired) return true;
    hold.Set(false); parked.Set(false);
    holdWired = holdBatch.Wire() == Result::Ok;
    return holdWired;
}
void ShutdownFieldReturnHold() {
    hold.Set(false); parked.Set(false);
    holdBatch.Shutdown(); holdWired = false;
}
void HoldFieldReturn(bool on) { hold.Set(on && holdWired); }
void ResumeFieldReturn() {
    auto *machine = TabMachine();
    hold.Set(false);
    // タブが消えていれば（部屋の切り替え等）ゲームが作り直す。止めた印は残さない。
    if (!machine || !parked.Get()) { parked.Set(false); return; }
    auto *tab = Tab(Manager());
    if (At<std::uint32_t>(tab, 32) != BsMenuTab_WaitUpdate_addr || At<std::uint32_t>(tab, 36)) {
        parked.Set(false); return;
    }
    // 止めた時と同じ切り替え。入口が部屋の条件を見て地図・部屋の画面・通知を出す。
    // 入口は命令のバイト・通知・ビットを書くだけで、地図などは後のゲームの更新が作るので、毎フレームの接続から呼んでよい。
    CALL(BsMenuTab_ChangeState)(machine, BsMenuTab_MapSyncTabsInUpdate_addr, 0);
    parked.Set(false);
}
void SettleParkedField() {
    if (parked.Get()) Flags() &= ~std::uint32_t(MenuFlags_CloseRequested);
}
void HideParkedField() {
    auto *mgr = Manager();
    if (!mgr || !parked.Get()) return;
    if (At<void *>(mgr, 484)) Global<g_BsMenuMapCommand_t>(g_BsMenuMapCommand_addr) = 0;
    if (At<void *>(mgr, 488)) Global<g_BsMenuSubscreenCommand_t>(g_BsMenuSubscreenCommand_addr) = 0;
}
BottomScreenSnapshot ReadBottomScreen() {
    BottomScreenImage s;
    s.room = CALL(Room_GetCurrentId)();
    s.flags = Flags();
    s.menu_state = Global<g_MenuOpenState_t>(g_MenuOpenState_addr);
    s.screen_list_empty = !Global<g_MenuScreenListHead_t>(g_MenuScreenListHead_addr);
    auto *mgr = Manager(); auto *tab = Tab(mgr);
    s.manager = mgr != nullptr; s.tab = tab != nullptr;
    if (mgr && tab) {
        s.map = At<void *>(mgr, 484); s.other = At<void *>(mgr, 488);
        auto *chat = At<void *>(mgr, 492);
        auto *keyboard = Global<g_BsSkb_t>(g_BsSkb_addr);
        s.chat = chat != nullptr;
        s.keyboard = reinterpret_cast<std::uintptr_t>(keyboard);
        if (chat) {
            s.chat_calc = At<std::uint32_t>(chat, 52);
            s.chat_adjustor = At<std::uint32_t>(chat, 56);
            s.chat_keyboard = reinterpret_cast<std::uintptr_t>(At<void *>(chat, 220));
        }
        if (keyboard) {
            s.keyboard_calc = At<std::uint32_t>(keyboard, 176);
            s.keyboard_adjustor = At<std::uint32_t>(keyboard, 180);
        }
        s.input_enabled = At<std::uint8_t>(tab, 6416) != 0;
        s.transition_a = At<std::uint8_t>(tab, 6419);
        s.transition_b = At<std::uint8_t>(tab, 6420);
        s.shown = At<std::uint16_t>(tab, 6578); s.moving = At<std::uint16_t>(tab, 6580);
        s.calc = At<std::uint32_t>(tab, 32); s.calc_adjustor = At<std::uint32_t>(tab, 36);
        s.tab_command = Global<g_BsMenuTabCommand_t>(g_BsMenuTabCommand_addr);
        s.map_command = Global<g_BsMenuMapCommand_t>(g_BsMenuMapCommand_addr);
        s.other_command = Global<g_BsMenuSubscreenCommand_t>(g_BsMenuSubscreenCommand_addr);
        s.held = parked.Get();
    }
    return DecodeBottomScreen(s);
}
void HideBottomScreen() {
    auto *mgr = Manager();
    if (!mgr) return;
    HideBottomScreen({
        &Global<g_BsMenuTabCommand_t>(g_BsMenuTabCommand_addr),
        &Global<g_BsMenuMapCommand_t>(g_BsMenuMapCommand_addr),
        &Global<g_BsMenuSubscreenCommand_t>(g_BsMenuSubscreenCommand_addr),
        At<void *>(mgr, 484) != nullptr, At<void *>(mgr, 488) != nullptr});
}
void RestoreBottomScreen() { Global<g_BsMenuTabCommand_t>(g_BsMenuTabCommand_addr) = 2; }
void CloseBottomMenu() { Global<g_BsMenuTabCommand_t>(g_BsMenuTabCommand_addr) = 3; }
void CloseBottomChat() {
    CloseBottomChat(Global<g_MenuInputResult_t>(g_MenuInputResult_addr), Flags());
}
void BottomScreenWait(unsigned ms) { svcSleepThread(std::int64_t(ms) * 1000000); }
#undef CALL
} // namespace gohan::game
