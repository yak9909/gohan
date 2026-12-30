#include "features/drop_method/drop_method.hpp"
#include "core/frame.hpp"
#include "game/drop.hpp"
#include "game/hook_batch.hpp"
#include "game/particle_guard.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/timed_repeat.hpp"

namespace gohan::features::drop_method {
namespace {
constexpr const char *Title = "ドロップする";
bool ready = false, told = false, automatic = false, auto_told = false, rush = false;
ui::TimedRepeat repeat({250, 100});

// 置く物。置けない時は、理由を返す。
const char *Item(menu::s32 &item) {
    if (!ready) return "この版のゲームでは使えません";
    if (!menu::ReadSetting(static_cast<menu::u16>(menu::MenuId::ItemsDropItem), item) || item < 0 || item > 0x7FFF)
        return "置くアイテムを「ドロップアイテム」で選んでください";
    return game::drop::Droppable(std::uint16_t(item)) ? nullptr : "このアイテムは使えません";
}
void Drop(bool holding) {
    if (!holding) { repeat.Reset(); told = false; return; }
    if (!repeat.Step(1, ui::input::NowMs())) return;
    menu::s32 item = 0;
    const char *why = Item(item);
    if (!why) game::drop::AtFeet(std::uint16_t(item)); // 置く所はゲームが選ぶ。無い時は、次の回を待つ
    else if (!told) { menu::PostText(Title, why, true); told = true; }
}
// 歩いた所へ続けて置く。毎フレーム試し、置ける所が無ければ何もしない。
void StepAuto() {
    menu::s32 item = 0;
    const char *why = Item(item);
    if (!why) { auto_told = false; game::drop::Auto(std::uint16_t(item), rush); }
    else if (!auto_told) { menu::PostText("オートドロップ", why, true); auto_told = true; }
}
void Step() {
    game::drop::Step();
    if (automatic) StepAuto();
}
menu::Result SetAuto(bool on) {
    if (on && !ready) return menu::Result::Unsupported;
    automatic = on;
    auto_told = false;
    return menu::Result::Ok;
}
bool IsAuto() { return automatic; }
menu::Result SetRush(bool on) { rush = on; return menu::Result::Ok; }
bool IsRush() { return rush; }
menu::Result SetOverlap(bool on) { return ready && game::drop::SetOverlap(on) ? menu::Result::Ok : menu::Result::Unsupported; }
menu::Result SetAlone(bool on) { return game::drop::SetAlone(on && ready) || !on ? menu::Result::Ok : menu::Result::Unsupported; }
bool Wire() {
    game::particle_guard::Wire(); // 続けて置くと、粒の演出が増える。使えない版では、守りが無いだけ
    ready = game::drop::Wire();
    if (!ready) return true; // 項目は残し、使った時に理由を出す
    const auto added = core::frame::Global().Add(Step, 57).result;
    if (added == core::frame::Result::Queued || added == core::frame::Result::Unchanged) return true;
    game::PausedGame pause;
    game::drop::Shutdown();
    game::particle_guard::Shutdown();
    ready = false;
    return false;
}
void Shutdown() {
    game::PausedGame pause;
    core::frame::Global().Remove(Step);
    game::drop::Shutdown();
    game::particle_guard::Shutdown();
    ready = false;
}
void Method(menu::s32 value) { game::drop::SetMethod(value); }
void Anim(menu::s32 value) { game::drop::SetAnim(value); }
void Flags(menu::s32 value) { game::drop::SetFlags(value); }
#ifdef GOHAN_DEV
menu::Result Unlimited(bool on) { game::drop::SetUnlimited(on); return menu::Result::Ok; }
#endif
const core::Feature feature{"drop_method", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::ItemsDropRun, menu::Hold{.step = Drop}),
    GOHAN_ITEM(menu::MenuId::ItemsDropFlags, menu::SettingValue{.applied = Flags}),
    GOHAN_ITEM(menu::MenuId::ItemsDropMethod, menu::SettingValue{.applied = Method}),
    GOHAN_ITEM(menu::MenuId::ItemsDropAnim, menu::SettingValue{.applied = Anim}),
    GOHAN_ITEM(menu::MenuId::ItemsDropAuto, menu::Patch{.set = SetAuto, .is_active = IsAuto}),
    GOHAN_ITEM(menu::MenuId::ItemsDropRush, menu::Patch{.set = SetRush, .is_active = IsRush}),
    GOHAN_ITEM(menu::MenuId::ItemsDropOverlap, menu::Patch{.set = SetOverlap, .is_active = game::drop::Overlap}),
    GOHAN_ITEM(menu::MenuId::ItemsDropAlone, menu::Patch{.set = SetAlone, .is_active = game::drop::Alone}),
#ifdef GOHAN_DEV
    GOHAN_ITEM(menu::MenuId::DevDropUnlimited, menu::Patch{.set = Unlimited, .is_active = game::drop::Unlimited}),
#endif
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::drop_method
