#include "features/item_pick/item_pick.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "game/item_names.hpp"
#include "game/pocket_select.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"
#include <cstdio>

namespace gohan::features::item_pick {
namespace {
namespace select = game::pocket_select;
namespace block = core::input_block;
constexpr const char *Title = "ドロップアイテム";
enum class Phase { Off, Waiting, Picking } phase = Phase::Off;
bool wired = false, b_held = true;
int seen = -1; // 最後に入れた枠
std::uint32_t item = 0;
block::Owner owner;

void Tell(const char *text, bool red = false) { menu::PostText(Title, text, red); }
menu::Result Run() {
    if (!wired) return menu::Result::Unsupported;
    if (phase != Phase::Off) { // もう一度実行したら、やめる
        if (phase == Phase::Picking) select::Stop();
        phase = Phase::Off;
        Tell("選ぶのをやめました");
        return menu::Result::Told;
    }
    if (select::Now() != select::Mode::Off) return menu::Result::Busy;
    game::items::SharedNames().Request();
    phase = Phase::Waiting;
    if (!select::Ready()) Tell("持ち物を開いて、アイテムを1つ選んでください");
    return menu::Result::Told;
}
void TellItem() {
    char name[96], text[128];
    if (!game::items::SharedNames().NameUtf8(std::uint16_t(item), name, sizeof(name))) name[0] = '\0';
    std::snprintf(text, sizeof(text), "%04X %s (フラグ %04X) にしました", unsigned(std::uint16_t(item)), name, unsigned(item >> 16));
    Tell(text);
}
void Step() {
    const auto pad = ui::input::Read();
    const bool menu_open = ui::native_panels::PanelInput().Blocked();
    const bool b = menu_open || (pad.buttons & ui::input::button::B), pressed = b && !b_held;
    b_held = b;
    if (phase == Phase::Waiting && !menu_open && select::Ready() && select::Start(select::Mode::One)) {
        phase = Phase::Picking;
        seen = -1;
        item = 0;
        Tell("印を付けたアイテムに決まります。Bで終わります");
    }
    if (phase == Phase::Picking) {
        if (const int slot = select::Slot(); slot >= 0 && slot != seen) {
            seen = slot;
            const auto picked = select::Item();
            const auto flag_id = static_cast<menu::u16>(menu::MenuId::ItemsDropFlags);
            menu::s32 previous;
            if (picked && menu::ReadSetting(flag_id, previous) && menu::WriteSetting(flag_id, std::uint16_t(picked >> 16))) {
                if (menu::WriteSetting(static_cast<menu::u16>(menu::MenuId::ItemsDropItem), std::uint16_t(picked))) item = picked;
                else { menu::WriteSetting(flag_id, previous); Tell("このアイテムは使えません", true); }
            } else Tell("このアイテムは使えません", true);
        }
        const bool closed = select::Now() != select::Mode::One; // 持ち物を閉じた
        if (closed || (pressed && !menu_open)) {
            if (!closed) select::Stop();
            phase = Phase::Off;
            if (item) TellItem();
        }
    }
    // B は選ぶのをやめるのに使うので、持ち物の画面へは渡さない。
    block::Global().Set(owner, {phase == Phase::Picking ? block::part::B : 0, 0});
}
bool Wire() {
    // 使えない版では、項目が「対応していない」になる。選ぶ部品と持ち物の画面のフックは、ゴミ箱の機能が先に用意する。
    if (block::Global().Acquire("item pick", owner) != block::Result::Ok) return false;
    const auto r = core::frame::Global().Add(Step, 59).result; // ゴミ箱（58）が画面を見た後
    wired = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
    return wired;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    block::Global().Release(owner);
    wired = false;
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::DevDropPick, menu::Trigger{.run = Run})};
const core::Feature feature{"item_pick", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::item_pick
#endif
