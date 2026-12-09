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
    auto *mgr = Manager();
    auto *tab = Tab(mgr);
    if (!tab || !parked.Get() || At<std::uint32_t>(tab, 32) != BsMenuTab_WaitUpdate_addr || At<std::uint32_t>(tab, 36)) {
        parked.Set(false); return;
    }
    // 止めた先で入るはずだった状態 7（タブの入場の完了）の後始末を、入場だけ抜いて行う。
    At<std::uint8_t>(tab, 4493) = 1;
    At<std::uint8_t>(tab, 4881) = 1;
    if (CALL(MenuFlow_IsCurrentKind)(7, false)) CALL(MenuFlow_SignalKind7Complete)();
    else if (CALL(MenuFlow_IsCurrentKind)(13, false)) CALL(MenuFlow_SignalKind13Complete)();
    Flags() &= ~std::uint32_t(MenuFlags_CloseRequested);
    At<std::uint8_t>(tab, 6422) = 1;
    At<std::int8_t>(tab, 6427) = -1;
    // 印はここで下りる。メニューの経路では上の段のタブが出たまま残るが、退場の命令はここでは出さない
    // （タブが静止してから、貸し出しの従来の手順が出す）。
    CALL(BsMenuTab_ChangeState)(TabMachine(), BsMenuTab_TabSelectUpdate_addr, 0);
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
void CloseBottomMenu() {
    // 命令 3 の入口は「選んでいるタブの番号」（+6427）のボタンだけを外す。持ち物を X で開いた時などは
    // 番号が -1 のままで、選択が残ったボタンを次に押すと閉じる音が鳴る。番号に関わらず選択が残ったボタンを
    // ゲームの外し方（タブ選択の時の手順）で外してから命令を出す。
    constexpr unsigned Buttons = 1948, Stride = 388, Count = 11, Selected = 384;
    constexpr std::uint32_t SoundSelectedOn = 0x010003F2; // 開いていないタブを押した時の音
    if (auto *tab = Tab(Manager())) {
        const auto chosen = At<std::int8_t>(tab, 6427);
        for (unsigned i = 0; i < Count; ++i) {
            auto *button = static_cast<std::uint8_t *>(tab) + Buttons + Stride * i;
            if (static_cast<int>(i) != chosen && !At<std::uint8_t>(button, Selected)) continue;
            At<std::uint8_t>(button, 217) = 1;
            At<std::uint32_t>(button, 204) = SoundSelectedOn;
            At<std::uint8_t>(button, 218) = 1;
            At<std::uint8_t>(button, Selected) = 0;
            At<std::uint8_t>(button, Selected + 1) = 0;
            // 見た目を選択の欄に合わせる（ボタンの仮想表 +28）。
            if (auto *vtable = At<void *>(button, 0))
                if (auto apply = At<void (*)(void *, int)>(vtable, 28)) apply(button, 0);
        }
    }
    Global<g_BsMenuTabCommand_t>(g_BsMenuTabCommand_addr) = 3;
}
void CloseBottomChat() {
    CloseBottomChat(Global<g_MenuInputResult_t>(g_MenuInputResult_addr), Flags());
}
void CloseBottomKeyboard() {
    // 取消のボタンを押した時と同じ結果を知らせる（キーボードの入力待ちの取消の枝と同じ書き方）。
    // キーボードを開いた親（チャット・コメント入力など）がこれを見て、自分でキーボードを閉じ、自分も片付く。
    // キーボードへ直に閉じる要求を出すと、親が結果を受け取らず残る（コメント入力で確かめた）。
    auto *keyboard = Global<g_BsSkb_t>(g_BsSkb_addr);
    if (!keyboard || At<std::uint32_t>(keyboard, 176) != BsSkb_Wait_Calc_addr) return;
    if (At<std::uint8_t>(keyboard, 4424)) Global<g_MenuInputResult_t>(g_MenuInputResult_addr) = 0;
    CALL(TextInput_PublishResult)(1, AcnlKeyboard_Cancel);
}
void RequestBottomScreenClose() { Flags() |= MenuFlags_CloseRequested; }
void ClearBottomScreenClose() { Flags() &= ~std::uint32_t(MenuFlags_CloseRequested); }
void BottomScreenWait(unsigned ms) { svcSleepThread(std::int64_t(ms) * 1000000); }
#undef CALL
} // namespace gohan::game
