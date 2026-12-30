#include "features/player_call/player_call.hpp"
#include "core/frame.hpp"
#include "game/player_call.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include <array>
#include <string>
#include <vector>

namespace gohan::features::player_call {
namespace {
namespace call = game::player_call;
constexpr const char *Title = "プレイヤーを呼ぶ";
call::Snapshot selected;
std::array<unsigned, call::Slots> rowSlots{};
unsigned count = 0;
bool ready = false, picking = false;
void Close() {
    if (picking) ui::native_panels::Choices().Close();
    picking = false;
    count = 0;
    selected = {};
}
menu::Result Pick() {
    if (!ready) return menu::Result::Unsupported;
    auto &panel = ui::native_panels::Choices();
    if (picking) { Close(); return menu::Result::Ok; }
    if (panel.InUse() || ui::native_panels::Catalog().InUse()) return menu::Result::Busy;
    if (!call::Read(selected)) return menu::Result::NotReady;
    count = 0;
    std::vector<std::u16string> rows;
    for (unsigned i = 0; i < call::Slots; ++i) {
        if (!call::Eligible(selected, i)) continue;
        std::u16string name(1, char16_t(u'1' + i));
        name += u" ";
        name += selected.people[i].name.data();
        rows.emplace_back(std::move(name));
        rowSlots[count++] = i;
    }
    if (!count) {
        menu::PostText(Title, "同じ場所に呼べるプレイヤーはいません", true);
        return menu::Result::Told;
    }
    rows.emplace_back(u"やめる");
    if (!panel.Show(std::move(rows), int(count))) return menu::Result::Busy;
    picking = true;
    return menu::Result::Ok;
}
void Step() {
    if (!picking) return;
    auto &panel = ui::native_panels::Choices();
    const int row = panel.Content().TakeDecision();
    if (row < 0) {
        if (panel.InUse()) return;
        if (const char *why = panel.Content().Failure(); *why) menu::PostText(Title, why, true);
        Close();
        return;
    }
    if (unsigned(row) >= count) { Close(); return; }
    const auto result = call::Run(selected, rowSlots[unsigned(row)]);
    Close();
    if (result == game::Result::Ok) menu::PostText(Title, "呼び出しを送りました");
    else if (result == game::Result::NotReady) menu::PostText(Title, "同じ場所にいるか確かめてください", true);
    else menu::PostText(Title, "呼び出しを送れませんでした", true);
}
bool Wire() {
    ready = call::Wire();
    const auto r = core::frame::Global().Add(Step, 48).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() { core::frame::Global().Remove(Step); ready = false; Close(); }
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::PlayerCall, menu::Trigger{.run = Pick})};
const core::Feature feature{"player_call", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::player_call
