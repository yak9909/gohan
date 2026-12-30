#include "features/pretendo/pretendo.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/hook_batch.hpp"
#include "game/pretendo.hpp"
#include "game/pretendo_rules.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::pretendo {
namespace {
using game::pretendo::Fix;
core::Signal connect_off, island_off, friends_off, chat_off, guard_off, town_off, design_off, display_off, changed;
void Failed(menu::Result why) {
    menu::Notice notice;
    menu::NoticeFailed(notice, "Pretendo", why);
    menu::PostNotice(notice);
}
struct Told { Fix guard; const char *text; };
constexpr Told told[] = {{Fix::PostGuard, "ゲームを壊す掲示板の書き込みを防ぎました"},
                         {Fix::TownGuard, "ゲームを壊す村のデータを防ぎました"},
                         {Fix::DesignGuard, "ほかの人によるマイデザインやセーブの書きかえを防ぎました"},
                         {Fix::IslandDisplay, "島で、村の展示や旗などのデザインの書きかえを防ぎました"}};
unsigned untold = 0; // 防いだが、まだ知らせていない守り。通知の枠は 1 つなので、1 フレームに 1 つずつ出す
// 値は起動の途中やメニューのスレッドからも来る。ゲームの命令は、フレームの処理で書き換える。
template <core::Signal &Off> void Keep(menu::s32 on) { Off.Set(!on); changed.Set(); }
void Step() {
    if (changed.Take()) {
        const auto wanted = [](const core::Signal &off, Fix fix) { return off.Get() ? 0u : unsigned(fix); };
        const unsigned fixes = wanted(island_off, Fix::IslandRoom) | wanted(friends_off, Fix::FriendRoom) |
                               wanted(chat_off, Fix::PrivateChat) | wanted(guard_off, Fix::PostGuard) |
                               wanted(town_off, Fix::TownGuard) | wanted(design_off, Fix::DesignGuard) |
                               wanted(display_off, Fix::IslandDisplay);
        auto result = game::pretendo::Keep(fixes);
        // 直しを入れられない時は、つながない。OFF は、直しの結果に関わらず必ず試す。
        if (const bool on = !connect_off.Get(); on != game::pretendo::IsOn() && (!on || result == game::Result::Ok)) {
            const auto connected = game::pretendo::Set(on);
            if (result == game::Result::Ok) result = connected;
        }
        if (result != game::Result::Ok) Failed(menu::FromGame(result));
    }
    untold |= game::pretendo::TakeBlocked();
    for (const auto &one : told) {
        if (!(untold & one.guard)) continue;
        if (menu::PostText("通信", one.text, true)) untold &= ~unsigned(one.guard);
        break;
    }
}
bool Wire() {
    game::pretendo::Wire(); // 使えない版では、最初のフレームで「使えない」と知らせる
    changed.Set(); // 既定の値は届かないので、最初のフレームで今の値（初めは全部 ON）を入れる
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
    GOHAN_ITEM(menu::MenuId::GamePretendoConnect, menu::SettingValue{.applied = Keep<connect_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoGuard, menu::SettingValue{.applied = Keep<guard_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoTownGuard, menu::SettingValue{.applied = Keep<town_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoDesignGuard, menu::SettingValue{.applied = Keep<design_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoIslandDisplay, menu::SettingValue{.applied = Keep<display_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoIsland, menu::SettingValue{.applied = Keep<island_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoFriends, menu::SettingValue{.applied = Keep<friends_off>}),
    GOHAN_ITEM(menu::MenuId::GamePretendoChat, menu::SettingValue{.applied = Keep<chat_off>}),
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::pretendo
