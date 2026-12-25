#include "features/view_dev/view_dev.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "game/field_view.hpp"
#include "game/hook_batch.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::view_dev {
namespace {
namespace view = game::field_view;

bool told = false;
void Step() {
    view::Step();
    const bool crowded = view::Crowded();
    if (crowded && !told) menu::PostText("映る広さを変える", "ここは物が多いので、遠くの物を減らしています");
    told = crowded;
}
bool Wire() {
    const auto r = core::frame::Global().Add(Step, 48).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    // 使えない版では、その項目だけが「対応していない」になる
    view::Wire();
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    game::PausedGame pause;
    view::Shutdown();
}
menu::Result SetFlat(bool on) {
    const auto result = menu::FromGame(view::SetFlat(on));
    if (result == menu::Result::Ok && view::FlatWaiting()) menu::PostText("地面と物を平らにする", "建物に入って、外へ出ると変わります");
    return result;
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevViewFlat, menu::Patch{.set = SetFlat, .is_active = view::FlatActive}),
    GOHAN_ITEM(menu::MenuId::DevViewWide, menu::Patch{.set = [](bool on) { return menu::FromGame(view::SetWide(on)); }, .is_active = view::WideActive}),
    GOHAN_ITEM(menu::MenuId::DevViewAngle, menu::SettingValue{.applied = [](menu::s32 v) { view::SetAngle(int(v)); }}),
};
const core::Feature feature{"view_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::view_dev
#endif
