#include "features/motion_dev/motion_dev.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "game/hook_batch.hpp"
#include "game/patch_set.hpp"
#include "game/player_anim.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include <cstdio>
#include <string>
#include <vector>

namespace gohan::features::motion_dev {
namespace {
namespace anim = game::player_anim;
constexpr const char *Title = "アニメの速さ";
bool wired = false;

// ---- メニューの動き ----
// ゲームの 2D のアニメは、1 か所の関数が時刻を進める。くり返さない物は「時刻と、最後のコマの小さい方」を入れるので、
// いつも最後のコマを入れさせる。終わりの判定・最後の絵・後片付けは、元の順番のまま走る。
const game::PatchWord instant_words[] = {
    {0x005689C4, 0xEEB00A60, 0x32511EDA}, // 順再生: vmovcc.f32 s0, s1 → vmov.f32 s0, s1
    {0x00568984, 0xE1A00000, 0xEEE5658E}, // 逆再生: 途中の枝を通さず、最初のコマへ
};
game::PatchSet instant(game::NativePatchMemory(), instant_words);

// ---- 自分のアニメ ----
int percent = 400;
bool picking = false;
std::uint32_t list = 0; // 自分が出した一覧の番号
std::vector<std::uint16_t> shown;

std::string Label(std::uint16_t id) {
    const char *name = anim::Name(id);
    char number[8];
    std::snprintf(number, sizeof(number), "%03X", unsigned(id));
    return *name ? name : number;
}
menu::Result Pick() {
    auto &panel = ui::native_panels::Catalog();
    if (!wired) return menu::Result::Unsupported;
    if (picking && panel.Generation() == list) { panel.Close(); picking = false; return menu::Result::Ok; }
    if (panel.InUse()) return menu::Result::Busy;
    shown = anim::Recent().All();
    if (shown.empty()) { menu::PostText(Title, "まだ記録がありません", true); return menu::Result::Told; }
    std::vector<ui::lists::Row> rows;
    for (const auto id : shown) {
        const auto *rule = anim::Find(id);
        rows.push_back({.text = Label(id), .prefix = {}, .extra = rule ? std::to_string(int(rule->rate * 100 + 0.5f)) + "%" : std::string{}});
    }
    if (!panel.Show(std::move(rows), {}, true)) return menu::Result::Busy;
    list = panel.Generation();
    picking = true;
    return menu::Result::Ok;
}
void Step() {
    auto &panel = ui::native_panels::Catalog();
    if (picking && panel.Generation() != list) picking = false; // ほかの機能が差し替えた
    if (!picking) return;
    const int row = panel.TakeDecision();
    if (row < 0) { if (!panel.InUse()) picking = false; return; }
    if (std::size_t(row) >= shown.size()) return;
    const auto id = shown[std::size_t(row)];
    panel.Close();
    picking = false;
    if (anim::Remove(id)) { menu::PostText(Title, (Label(id) + " を元の速さに戻しました").c_str()); return; }
    if (!anim::Set({id, float(percent) / 100})) { menu::PostText(Title, "選べるのは32個までです", true); return; }
    menu::PostText(Title, (Label(id) + " を" + std::to_string(percent) + "%にしました").c_str());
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
    instant.Wire();
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    game::PausedGame pause;
    anim::Shutdown();
    instant.Shutdown();
    wired = false;
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevMenuInstant, menu::Patch{.set = [](bool on) { return menu::FromGame(instant.Set(on)); }, .is_active = [] { return instant.IsApplied(); }}),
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
