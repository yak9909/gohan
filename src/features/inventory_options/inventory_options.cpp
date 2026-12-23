#include "features/inventory_options/inventory_options.hpp"
#include "game/inventory_options.hpp"
#include "game/hook_batch.hpp"
#include "core/frame.hpp"
#include "core/request.hpp"
#include "core/signal.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::inventory_options {
namespace {
namespace game_options = game::inventory_options;
constexpr const char *Title = "持ち物の選べる項目を増やす";
core::Request<menu::s32> pending;
core::Signal ready;
void Tell(const char *message) { menu::PostText(Title, message, true); }
void Told(game_options::Notice n) {
    switch (n) {
    case game_options::Notice::PocketFull: Tell("持ち物に空きがありません。"); return;
    case game_options::Notice::StorageFull: Tell("収納に空きがありません。"); return;
    case game_options::Notice::BankFull: Tell("余ったベルを貯金できません。"); return;
    }
}
void Step() {
    menu::s32 value;
    if (!pending.TryTake(value)) return;
    const auto result = game_options::SetMask(static_cast<unsigned>(value));
    if (result == game::Result::Failed) Tell("持ち物の項目のパッチが競合しています。");
    else if (result != game::Result::Ok) {
        menu::Notice notice;
        menu::NoticeFailed(notice, Title, menu::FromGame(result));
        menu::PostNotice(notice);
    }
}
void Applied(menu::s32 value) {
    // 起動時の保存の戻しはメインのスレッドから来る。ゲームのメモリはフレームの処理で書く。
    if (!ready.Get() || !pending.TrySubmit(value)) {
        menu::Notice notice;
        menu::NoticeFailed(notice, Title, ready.Get() ? menu::Result::Busy : menu::Result::Unsupported);
        menu::PostNotice(notice);
    }
}
bool Wire() {
    // フックは起動時にここで全部かける（ゲームのスレッドからはかけない）。項目が OFF の間は元の処理を通す。
    if (game_options::Wire(Told) != game::Result::Ok) return false;
    const auto change = core::frame::Global().Add(Step, 57);
    if (change.result != core::frame::Result::Queued && change.result != core::frame::Result::Unchanged) {
        game::PausedGame pause;
        game_options::Shutdown();
        return false;
    }
    ready.Set();
    return true;
}
void Shutdown() {
    game::PausedGame pause;
    ready.Set(false);
    core::frame::Global().Remove(Step);
    game_options::Shutdown();
}
const core::Feature feature{"inventory_options", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::ItemsPocketOptions, menu::SettingValue{.applied = Applied})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::inventory_options
