#include "features/passport/passport.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/card_edit.hpp"
#include "game/bottom_screen.hpp"
#include "game/hook_batch.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"
#include <CTRPluginFramework.hpp>

namespace gohan::features::passport {
namespace {
core::Signal stopping, drained;
bool wired = false;
void Step() {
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
bool Wire() {
    stopping.Set(false); drained.Set(false);
    if (!game::card::EditWire()) return false;
    // 貸し出しの処理（110）の後で下画面の状態を見る。
    const auto added = core::frame::Global().Add(Step, 120).result;
    if (added != core::frame::Result::Queued && added != core::frame::Result::Unchanged) {
        game::PausedGame pause;
        game::card::EditShutdown();
        return false;
    }
    wired = true;
    return true;
}
void Shutdown() {
    if (!wired) return;
    stopping.Set();
    // 専用窓の終了要求をゲームのフレームで進めてからフックを外す。
    for (unsigned n = 0; n < 300 && !drained.Get(); ++n) game::BottomScreenWait(17);
    game::PausedGame pause;
    core::frame::Global().Remove(Step);
    game::card::EditShutdown();
    wired = false;
}
const core::Feature feature{"passport.edit", Wire, Shutdown, core::ShutdownStage::GameHooks};
} // namespace
const core::Feature &Feature() { return feature; }
} // namespace gohan::features::passport
