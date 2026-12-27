#include "features/drop_method/drop_method.hpp"
#include "core/frame.hpp"
#include "game/drop.hpp"
#include "game/hook_batch.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/timed_repeat.hpp"

namespace gohan::features::drop_method {
namespace {
constexpr const char *Title = "ドロップする";
bool ready = false, told = false;
ui::TimedRepeat repeat({250, 100});

void Drop(bool holding) {
    if (!holding) { repeat.Reset(); told = false; return; }
    if (!repeat.Step(1, ui::input::NowMs())) return;
    const char *why = nullptr;
    menu::s32 item = 0;
    if (!ready) why = "この版のゲームでは使えません";
    else if (!menu::ReadSetting(static_cast<menu::u16>(menu::MenuId::ItemsDropItem), item) || item < 0 || item > 0x7FFF)
        why = "置くアイテムを「ドロップアイテム」で選んでください";
    else if (!game::drop::Droppable(std::uint16_t(item))) why = "このアイテムは使えません";
    else game::drop::AtFeet(std::uint16_t(item)); // 置く所はゲームが選ぶ。無い時は、次の回を待つ
    if (why && !told) { menu::PostText(Title, why, true); told = true; }
}
void Step() { game::drop::Step(); }
bool Wire() {
    ready = game::drop::Wire();
    if (!ready) return true; // 項目は残し、使った時に理由を出す
    const auto added = core::frame::Global().Add(Step, 57).result;
    if (added == core::frame::Result::Queued || added == core::frame::Result::Unchanged) return true;
    game::PausedGame pause;
    game::drop::Shutdown();
    ready = false;
    return false;
}
void Shutdown() {
    game::PausedGame pause;
    core::frame::Global().Remove(Step);
    game::drop::Shutdown();
    ready = false;
}
void Method(menu::s32 value) { game::drop::SetMethod(value); }
void Anim(menu::s32 value) { game::drop::SetAnim(value); }
void Online(menu::s32 value) { game::drop::SetOnline(value); }
#ifdef GOHAN_DEV
menu::Result Unlimited(bool on) { game::drop::SetUnlimited(on); return menu::Result::Ok; }
#endif
const core::Feature feature{"drop_method", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::ItemsDropRun, menu::Hold{.step = Drop}),
    GOHAN_ITEM(menu::MenuId::ItemsDropMethod, menu::SettingValue{.applied = Method}),
    GOHAN_ITEM(menu::MenuId::ItemsDropAnim, menu::SettingValue{.applied = Anim}),
    GOHAN_ITEM(menu::MenuId::ItemsDropOnline, menu::SettingValue{.applied = Online}),
#ifdef GOHAN_DEV
    GOHAN_ITEM(menu::MenuId::DevDropUnlimited, menu::Patch{.set = Unlimited, .is_active = game::drop::Unlimited}),
#endif
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::drop_method
