#include "features/feet_name/feet_name.hpp"
#include "features/feet_name/tracker.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/feet_item.hpp"
#include "game/item_names.hpp"
#include "menu_ids.hpp"
#include "ui/feet_label.hpp"

namespace gohan::features::feet_name {
namespace {
core::Signal enabled, wired;
Tracker tracker;

void Step() {
    std::uint32_t value = 0;
    if (!wired.Get() || !enabled.Get() || !game::feet_item::Read(value) || !game::feet_item::HasItem(value)) {
        tracker.Clear(ui::feet_label::Set);
        return;
    }
    auto &names = game::items::SharedNames();
    tracker.Step(true, value, names.Settled(),
        [&names](std::uint16_t id, char *out, std::size_t capacity) {
            return names.NameUtf8(id, out, capacity);
        }, ui::feet_label::Set);
}
menu::Result Set(bool on) {
    if (!wired.Get()) return menu::Result::Unsupported;
    enabled.Set(on);
    return menu::Result::Ok;
}
bool Active() { return enabled.Get(); }
bool Wire() {
    const auto result = core::frame::Global().Add(Step, 49).result;
    wired.Set(result == core::frame::Result::Queued || result == core::frame::Result::Unchanged);
    return wired.Get();
}
void Shutdown() {
    enabled.Set(false);
    wired.Set(false);
    ui::feet_label::Stop();
    core::frame::Global().Remove(Step);
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::ItemsFeetName, menu::Patch{.set = Set, .is_active = Active})};
const core::Feature feature{"feet_name", Wire, Shutdown, core::ShutdownStage::GameHooks};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
}
