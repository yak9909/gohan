#include "features/field_touch/field_touch.hpp"
#include "game/field_touch.hpp"
#include "game/hook_batch.hpp"
#include "core/frame.hpp"
#include "core/request.hpp"
#include "core/signal.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::field_touch {
namespace {
namespace touch = game::field_touch;
core::Request<menu::s32> pending;
core::Signal ready;
void Failed(menu::Result result) {
    menu::Notice notice;
    menu::NoticeFailed(notice, "アイテムの拾い方", result);
    menu::PostNotice(notice);
}
void Step() {
    menu::s32 value;
    if (!pending.TryTake(value)) return;
    const auto result = touch::SetPick(static_cast<touch::Pick>(value));
    if (result != game::Result::Ok) Failed(menu::FromGame(result));
}
void Applied(menu::s32 value) {
    // 起動時の保存の戻しはメインのスレッドから来る。ゲームのメモリはフレームの処理で書く。
    if (!ready.Get()) { if (value) Failed(menu::Result::Unsupported); }
    else if (!pending.TrySubmit(value)) Failed(menu::Result::Busy);
}
menu::Result SetKeepHidden(bool on) { return menu::FromGame(touch::SetKeepHidden(on)); }
menu::Result SetHouse(bool on) { return menu::FromGame(touch::SetHouse(on)); }
menu::Result SetIslandFriend(bool on) { return menu::FromGame(touch::SetIslandFriend(on)); }
bool Wire() {
    if (!touch::Wire()) return true; // 項目は残し、使った時に理由を出す
    const auto added = core::frame::Global().Add(Step, 57).result;
    if (added != core::frame::Result::Queued && added != core::frame::Result::Unchanged) {
        game::PausedGame pause;
        touch::Shutdown();
        return false;
    }
    ready.Set();
    return true;
}
void Shutdown() {
    game::PausedGame pause;
    ready.Set(false);
    core::frame::Global().Remove(Step);
    touch::Shutdown();
}
const core::Feature feature{"field_touch", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::ItemsPickMode, menu::SettingValue{.applied = Applied}),
    GOHAN_ITEM(menu::MenuId::ItemsPickHidden, menu::Patch{.set = SetKeepHidden, .is_active = touch::KeepHidden}),
    GOHAN_ITEM(menu::MenuId::GameIndoorTouch, menu::Patch{.set = SetHouse, .is_active = touch::House}),
    GOHAN_ITEM(menu::MenuId::GameIslandFriend, menu::Patch{.set = SetIslandFriend, .is_active = touch::IslandFriend}),
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::field_touch
