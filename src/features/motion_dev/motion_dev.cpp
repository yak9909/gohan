#include "features/motion_dev/motion_dev.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "game/hook_batch.hpp"
#include "game/menu_motion.hpp"
#include "game/player_anim.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include <cstdio>
#include <string>
#include <vector>

namespace gohan::features::motion_dev {
namespace {
namespace anim = game::player_anim;
constexpr const char *Title = "アニメの速さ";
bool wired = false;

// ---- 自分のアニメ ----
int percent = 400;
bool picking = false;
std::uint32_t list = 0; // 自分が出した一覧の番号
std::vector<std::uint16_t> shown;
bool b_held = true; // 開いた時に押していた B では閉じない

std::string Label(std::uint16_t id) {
    const char *name = anim::Name(id);
    char number[8];
    std::snprintf(number, sizeof(number), "%03X", unsigned(id));
    return *name ? name : number;
}
std::string Speed(std::uint16_t id) {
    const auto *rule = anim::Find(id);
    return rule ? std::to_string(int(rule->rate * 100 + 0.5f)) + "%" : std::string{};
}
menu::Result Pick() {
    auto &panel = ui::native_panels::Catalog();
    if (!wired) return menu::Result::Unsupported;
    if (picking && panel.Generation() == list) { panel.Close(); picking = false; return menu::Result::Ok; }
    if (panel.InUse()) return menu::Result::Busy;
    shown = anim::Recent().All();
    if (shown.empty()) { menu::PostText(Title, "まだ記録がありません", true); return menu::Result::Told; }
    std::vector<ui::lists::Row> rows;
    for (const auto id : shown) rows.push_back({.text = Label(id), .prefix = {}, .extra = Speed(id)});
    if (!panel.Show(std::move(rows), {}, true)) return menu::Result::Busy;
    list = panel.Generation();
    picking = b_held = true;
    return menu::Result::Ok;
}
void Step() {
    auto &panel = ui::native_panels::Catalog();
    if (picking && panel.Generation() != list) picking = false; // ほかの機能が差し替えた
    if (!picking) return;
    // 続けて選べるように、選んでも閉じない。B で閉じる（メニューを開いている間の B は、メニューの物）。
    const bool b = ui::native_panels::PanelInput().Blocked() || (ui::input::Read().buttons & ui::input::button::B);
    const bool close = b && !b_held;
    b_held = b;
    if (close && !ui::native_panels::PanelInput().Blocked()) { panel.Close(); picking = false; return; }
    const int row = panel.TakeDecision();
    if (row < 0) { if (!panel.InUse()) picking = false; return; }
    if (std::size_t(row) >= shown.size()) return;
    const auto id = shown[std::size_t(row)];
    if (!anim::Remove(id) && !anim::Set({id, float(percent) / 100})) { menu::PostText(Title, "選べるのは32個までです", true); return; }
    panel.SetExtra(row, Speed(id)); // 結果は行の右の数字で分かるので、通知は出さない
}
menu::Result Clear() {
    if (!wired) return menu::Result::Unsupported;
    anim::Clear();
    return menu::Result::Ok;
}
menu::Result SetTools(bool on) {
    if (!wired) return menu::Result::Unsupported;
    anim::QuickToolsOn(on);
    return menu::Result::Ok;
}

bool Wire() {
    const auto r = core::frame::Global().Add(Step, 47).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    // 使えない版では、その項目だけが「対応していない」になる
    wired = anim::Wire() == game::Result::Ok;
    game::menu_motion::Wire();
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    game::PausedGame pause;
    anim::Shutdown();
    game::menu_motion::Shutdown();
    wired = false;
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevMenuInstant, menu::Patch{.set = [](bool on) { return menu::FromGame(game::menu_motion::Set(on)); }, .is_active = game::menu_motion::IsActive}),
    GOHAN_ITEM(menu::MenuId::DevAnimTools, menu::Patch{.set = SetTools, .is_active = anim::QuickToolsActive}),
    GOHAN_ITEM(menu::MenuId::DevAnimRate, menu::SettingValue{.applied = [](menu::s32 v) { percent = v; }}),
    GOHAN_ITEM(menu::MenuId::DevAnimPick, menu::Trigger{.run = Pick}),
    GOHAN_ITEM(menu::MenuId::DevAnimClear, menu::Trigger{.run = Clear}),
};
const core::Feature feature{"motion_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::motion_dev
#endif
