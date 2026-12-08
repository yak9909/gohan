#include "game/bottom_screen.hpp"
#include "game/generated/api.hpp"
#include <3ds.h>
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
