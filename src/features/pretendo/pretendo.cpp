#include "features/pretendo/pretendo.hpp"
#include "core/frame.hpp"
#include "game/hook_batch.hpp"
#include "game/pretendo.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::pretendo {
namespace {
menu::Result Set(bool on) { return menu::FromGame(game::pretendo::Set(on)); }
void Step() {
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
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::GamePretendo, menu::Patch{.set = Set, .is_active = game::pretendo::IsOn})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::pretendo
