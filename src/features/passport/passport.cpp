#include "features/passport/passport.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/card_edit.hpp"
#include "game/card_lifecycle.hpp"
#include "game/card_shutdown.hpp"
#include "game/bottom_screen.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"
#include "menu_ids.hpp"
#include <CTRPluginFramework.hpp>


namespace gohan::features::passport {
namespace {
core::Signal stopping;
core::Signal drained, wired, exiting;
core::Signal unusable; // 導入できなかった。待っても使えるようにならない
core::SpinMutex lifecycle;
void RequestStop() {
    if (stopping.RaiseOnce()) game::card::EditRequestStop();
}
void Step() {
    game::card::CallbackScope scope;
    // 前のフレームの一覧が残っていても、最終停止後に入力や画面を操作しない。
    if (!wired.Get()) return;
    if (stopping.Get()) {
        if (game::card::EditStop()) drained.Set();
        return;
    }
    const auto lease = ui::bottom_screen_lease::Status();
    auto *menu = CTRPluginFramework::PluginMenu::GetRunningInstance();
    const bool blocked = (menu && menu->IsOpen()) || lease.requested || lease.hidden || lease.restoring || !lease.restored || lease.stopping ||
                         ui::native_panels::PanelInput().Blocked();
    game::card::EditStep(blocked);
}
void Finish() {
    // 新たなフレーム操作を止め、停止するより先に登録を返す。競合しても無期限に待たない。
    if (!wired.Take()) return;
    for (unsigned n = 0; n < 32; ++n) {
        const auto result = core::frame::Global().Remove(Step).result;
        if (result == core::frame::Result::Queued || result == core::frame::Result::Unchanged) break;
        if (n != 31) game::BottomScreenWait(1);
    }
    // 通常の描画同期停止は使わない。停止中に所有するフックと操作を必ず解除する。
    game::card::FinishStopped(game::card::EditShutdown);
}
void Finalize() {
    // 起動や別スレッドの終了との競合を直列化する。終了通知を無制限に止めない。
    for (unsigned n = 0; n < 32; ++n) {
        if (lifecycle.TryLock()) { Finish(); lifecycle.Unlock(); return; }
        if (n != 31) game::BottomScreenWait(1);
    }
}
bool Wire() {
    if (exiting.Get() || !lifecycle.TryLock()) return false;
    if (wired.Get()) { lifecycle.Unlock(); return true; }
    stopping.Set(false); drained.Set(false);
    unusable.Set(false);
    if (!game::card::EditWire()) { unusable.Set(); lifecycle.Unlock(); return false; }
    if (exiting.Get()) {
        RequestStop();
        game::card::FinishStopped(game::card::EditShutdown);
        lifecycle.Unlock(); return false;
    }
    // 貸し出しの処理（110）の後で下画面の状態を見る。
    const auto added = core::frame::Global().Add(Step, 120).result;
    if (added != core::frame::Result::Queued && added != core::frame::Result::Unchanged) {
        unusable.Set();
        RequestStop();
        game::card::FinishStopped(game::card::EditShutdown);
        lifecycle.Unlock(); return false;
    }
    wired.Set();
    if (exiting.Get()) { RequestStop(); Finish(); lifecycle.Unlock(); return false; }
    lifecycle.Unlock();
    return true;
}
void Shutdown() {
    if (!wired.Get()) return;
    RequestStop();
    // ゲームのフレームが動く場合だけ、従来の純正取消・退場を待つ。
    for (unsigned n = 0; n < 300 && !drained.Get() && !exiting.Get() && wired.Get(); ++n) game::BottomScreenWait(17);
    Finalize();
}
menu::Result SetEnabled(bool enabled) {
    // 起動時の戻しは NotReady の間ずっと待つので、使えない時は使えないと答える。
    if (unusable.Get()) return menu::Result::Unsupported;
    if (!wired.Get() || stopping.Get() || exiting.Get()) return menu::Result::NotReady;
    return game::card::EditSetEnabled(enabled) ? menu::Result::Ok : menu::Result::NotReady;
}
bool IsEnabled() { return wired.Get() && !stopping.Get() && game::card::EditEnabledRequested(); }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::PlayerPassportEdit, menu::Patch{.set = SetEnabled, .is_active = IsEnabled}),
};
const core::Feature feature{"passport.edit", Wire, Shutdown, core::ShutdownStage::GameHooks};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
void StopForExit() {
    exiting.Set();
    // 終了通知で wrapper を外す前に、ゲームフレームを待たずにソパカの終了境界を通す。
    RequestStop();
    Finalize();
}
} // namespace gohan::features::passport
