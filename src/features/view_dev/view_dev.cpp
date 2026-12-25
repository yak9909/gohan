#include "features/view_dev/view_dev.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "game/field_view.hpp"
#include "game/hook_batch.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::view_dev {
namespace {
namespace view = game::field_view;

bool Wire() {
    const auto r = core::frame::Global().Add(view::Step, 48).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    // 使えない版では、その項目だけが「対応していない」になる
    view::Wire();
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(view::Step);
    game::PausedGame pause;
    view::Shutdown();
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevViewFlat, menu::Patch{.set = [](bool on) { return menu::FromGame(view::SetFlat(on)); }, .is_active = view::FlatActive}),
    GOHAN_ITEM(menu::MenuId::DevViewWide, menu::Patch{.set = [](bool on) { return menu::FromGame(view::SetWide(on)); }, .is_active = view::WideActive}),
    GOHAN_ITEM(menu::MenuId::DevViewAngle, menu::SettingValue{.applied = [](menu::s32 v) { view::SetAngle(int(v)); }}),
};
const core::Feature feature{"view_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::view_dev
#endif
