#include "features/island_overlay/island_overlay.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/island_identity.hpp"
#include "game/island_test_observe.hpp"
#include "menu_ids.hpp"
#include "ui/island_overlay.hpp"

namespace gohan::features::island_overlay {
namespace {
core::Signal wired, enabled, exiting;
void Step() {
    game::island_identity::Snapshot snapshot{};
    if (wired.Get() && enabled.Get() && !exiting.Get()) {
        game::island_test_observe::Step();
        game::island_identity::Read(snapshot);
    }
    if (!enabled.Get() || exiting.Get()) snapshot = {};
    ui::island_overlay::Set(snapshot);
    if (!enabled.Get() || exiting.Get()) ui::island_overlay::Hide();
}
menu::Result Set(bool on) {
    if (!wired.Get() || exiting.Get()) return menu::Result::Unsupported;
    enabled.Set(on);
    // 同じフレームのメニュー操作からOFFになったら、描画前にも取り下げる。
    if (!on) ui::island_overlay::Hide();
    return menu::Result::Ok;
}
bool Active() { return enabled.Get(); }
bool Wire() {
    if (!game::island_identity::Wire()) return true; // 非対応版ではこの項目だけ使えない
    const auto result = core::frame::Global().Add(Step, 49).result;
    wired.Set(result == core::frame::Result::Queued || result == core::frame::Result::Unchanged);
    return wired.Get();
}
void Shutdown() {
    StopForExit();
    wired.Set(false);
    for (unsigned i = 0; i < 32; ++i) {
        const auto result = core::frame::Global().Remove(Step).result;
        if (result == core::frame::Result::Queued || result == core::frame::Result::Unchanged) break;
    }
}
const menu::Bound bindings[]{GOHAN_ITEM(menu::MenuId::GameIslandOverlay, menu::Patch{.set = Set, .is_active = Active})};
const core::Feature feature{"island_overlay", Wire, Shutdown, core::ShutdownStage::GameHooks};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
void StopForExit() {
    exiting.Set();
    enabled.Set(false);
    ui::island_overlay::Stop();
}
}
