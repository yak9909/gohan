#include "features/pretendo/pretendo.hpp"
#include "core/frame.hpp"
#include "core/request.hpp"
#include "game/hook_batch.hpp"
#include "game/pretendo.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::pretendo {
namespace {
core::Request<menu::s32> pending;
void Failed(menu::Result why) {
    menu::Notice notice;
    menu::NoticeFailed(notice, "Pretendo向けの修正", why);
    menu::PostNotice(notice);
}
menu::Result Set(bool on) { return menu::FromGame(game::pretendo::Set(on)); }
// 値は起動の途中やメニューのスレッドからも来る。ゲームの命令は、フレームの処理で書き換える。
void Fixes(menu::s32 value) { if (!pending.TrySubmit(value)) Failed(menu::Result::Busy); }
void Step() {
    menu::s32 fixes;
    if (pending.TryTake(fixes)) if (const auto result = game::pretendo::Keep(unsigned(fixes)); result != game::Result::Ok) Failed(menu::FromGame(result));
    if (game::pretendo::TakeBlocked()) menu::PostText("通信", "ゲームを壊す掲示板の書き込みを防ぎました", true);
}
bool Wire() {
    game::pretendo::Wire(); // 使えない版では、項目が「使えない」と答える
    const auto added = core::frame::Global().Add(Step, 59).result;
    if (added == core::frame::Result::Queued || added == core::frame::Result::Unchanged) return true;
    game::PausedGame pause;
    game::pretendo::Shutdown();
    return false;
}
void Shutdown() {
    game::PausedGame pause;
    core::frame::Global().Remove(Step);
    game::pretendo::Shutdown();
}
const core::Feature feature{"pretendo", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::GamePretendoConnect, menu::Patch{.set = Set, .is_active = game::pretendo::IsOn}),
    GOHAN_ITEM(menu::MenuId::GamePretendoFixes, menu::SettingValue{.applied = Fixes}),
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::pretendo
