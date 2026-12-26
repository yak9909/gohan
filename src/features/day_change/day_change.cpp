#include "features/day_change/day_change.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/request.hpp"
#include "core/signal.hpp"
#include "game/day_change.hpp"
#include "game/day_change_table.hpp"
#include "game/hook_batch.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::day_change {
namespace {
namespace day = game::day_change;
namespace block = core::input_block;
constexpr const char *Title = "日替わり処理";
core::Request<menu::s32> pending[day::GroupCount];
core::Signal ready;
block::Owner input_owner;

void Failed(menu::Result why) {
    menu::Notice notice;
    menu::NoticeFailed(notice, Title, why);
    menu::PostNotice(notice);
}
// 値は起動の途中やメニューのスレッドからも来る。ゲームの命令は、フレームの処理で書き換える。
template <unsigned Group> void Applied(menu::s32 value) {
    if (!ready.Get()) Failed(menu::Result::Unsupported);
    else if (!pending[Group].TrySubmit(value)) Failed(menu::Result::Busy);
}
void Step() {
    menu::s32 value;
    for (unsigned group = 0; group < day::GroupCount; ++group) {
        if (!pending[group].TryTake(value)) continue;
        if (const auto result = day::Keep(group, std::uint32_t(value)); result != game::Result::Ok) Failed(menu::FromGame(result));
    }
    switch (day::Step()) {
    case day::Event::None: break;
    case day::Event::Started: menu::PostText(Title, "準備をしています。セーブもするので、電源を切らないでください"); break;
    case day::Event::Finished: menu::PostText(Title, "準備が終わりました"); break;
    case day::Event::Failed: menu::PostText(Title, "準備ができなかったので、スキップしません。会話を進めてください", true); break;
    }
    // 準備の間に会話を進めると、ゲームが同じ準備をもう一度頼んで止まる。
    block::Global().Set(input_owner, {day::Preparing() ? block::group::Everything : 0, 0});
}
bool Wire() {
    if (block::Global().Acquire("day change", input_owner) != block::Result::Ok) return false;
    const auto result = day::Wire();
    const auto added = core::frame::Global().Add(Step, 58).result; // しずえスキップの知らせ（60）より先
    if (added != core::frame::Result::Queued && added != core::frame::Result::Unchanged) {
        game::PausedGame pause;
        day::Shutdown();
        block::Global().Release(input_owner);
        return false;
    }
    if (result == game::Result::Ok) ready.Set();
    return true;
}
void Shutdown() {
    game::PausedGame pause;
    ready.Set(false);
    core::frame::Global().Remove(Step);
    day::Shutdown();
    block::Global().Release(input_owner);
}
menu::Result SetWithSkip(bool on) { return menu::FromGame(day::SetWithSkip(on)); }
const core::Feature feature{"day_change", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::TownDayWithSkip, menu::Patch{.set = SetWithSkip, .is_active = day::WithSkip}),
    GOHAN_ITEM(menu::MenuId::TownDayPlants, menu::SettingValue{.applied = Applied<day::Plants>}),
    GOHAN_ITEM(menu::MenuId::TownDayGround, menu::SettingValue{.applied = Applied<day::Ground>}),
    GOHAN_ITEM(menu::MenuId::TownDayTown, menu::SettingValue{.applied = Applied<day::Town>}),
    GOHAN_ITEM(menu::MenuId::TownDayShops, menu::SettingValue{.applied = Applied<day::Shops>}),
    GOHAN_ITEM(menu::MenuId::TownDayMail, menu::SettingValue{.applied = Applied<day::Mail>}),
    GOHAN_ITEM(menu::MenuId::TownDayPeople, menu::SettingValue{.applied = Applied<day::People>}),
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::day_change
