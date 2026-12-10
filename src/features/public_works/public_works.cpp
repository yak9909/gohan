#include "features/public_works/public_works.hpp"
#include "core/frame.hpp"
#include "game/town_buildings.hpp"
#include "menu_ids.hpp"
#include "world/frame_order.hpp"
#include "world/highlight.hpp"
#include "world/preview.hpp"
#include "features/public_works/texts.hpp"
#include "features/public_works/works_editor.hpp"
#include <CTRPluginFramework.hpp>
#include <string>

namespace gohan::features::public_works {
namespace {
namespace town = game::town;
using CTRPluginFramework::OSD;

int selected = -1;     // 選んだ建物のスロット
bool watching = false; // 移動の置き直しを毎フレーム見ている
bool lit = false;      // 「選んだ建物を光らせる」が ON。ON の間は選ぶたび・動かした後に光らせ直す

void LightSelected() {
    town::Slot slots[town::Slots];
    if (!lit || selected < 0 || !town::ReadSlots(slots) || !town::rules::IsBuilding(slots[selected].id)) return;
    const auto &s = slots[selected];
    world::Highlight::Select(s.id, s.x, s.y);
}

void Report(const char *title, const town::Outcome &o) {
    if (o.result != town::Result::Ok) { OSD::Notify(std::string(title) + ": " + ResultText(o.result), CTRPluginFramework::Color::Red); return; }
    const char *how = o.reloaded ? "完了（部屋を読み直しました）"
        : o.map == town::MapState::Refreshed ? "完了（その場で反映・地図も更新）"
        : o.map == town::MapState::Full ? "完了（その場で反映・地図は更新せず）"
                                         : "完了（その場で反映・地図は開いた時に更新）";
    OSD::Notify(std::string(title) + ": " + how + (o.reloaded ? std::string(" ") + WhyText(o.why) : ""));
}

// 移動の置き直しを待つ間だけ毎フレーム見る。終わったら外す。
void Watch() {
    if (!town::Pending()) return;
    const auto o = town::Step();
    if (o.pending) return;
    Report("選んだ建物を足元へ", o);
    if (o.result == town::Result::Ok && !o.reloaded) LightSelected();
    core::frame::Global().Remove(Watch);
    watching = false;
}
menu::Result Settle(const char *title, const town::Outcome &o) {
    if (o.pending) {
        if (!watching) { const auto r = core::frame::Global().Add(Watch, world::order::Control).result; watching = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged; }
        return menu::Result::Ok;
    }
    Report(title, o);
    return o.result == town::Result::Ok ? menu::Result::Ok : menu::Result::Failed;
}

#ifdef GOHAN_DEV
menu::Result PlaceHere(menu::u32 id) {
    unsigned x, y;
    if (!town::PlayerTile(x, y)) return Settle("足元に置く", {town::Result::NoPlayer});
    return Settle("足元に置く", town::Place(std::uint16_t(id), x, y));
}
menu::Result PickNearest() {
    town::Slot slots[town::Slots];
    unsigned x, y;
    if (!town::ReadSlots(slots) || !town::PlayerTile(x, y)) return menu::Result::NotReady;
    selected = town::rules::NearestTo(slots, x, y);
    if (selected < 0) { OSD::Notify("近くに建物がありません", CTRPluginFramework::Color::Red); return menu::Result::Failed; }
    const auto &s = slots[selected];
    OSD::Notify("選んだ建物: " + std::string(town::NameOf(s.id)) + "（番号 " + std::to_string(s.id) + "・マス " +
                std::to_string(s.x) + "," + std::to_string(s.y) + "）");
    LightSelected();
    return menu::Result::Ok;
}
menu::Result SetLit(bool on) {
    lit = on;
    if (on) LightSelected(); else world::Highlight::Clear();
    return menu::Result::Ok;
}
bool IsLit() { return lit; }
menu::Result RemoveSelected() {
    const auto o = town::Remove(selected < 0 ? town::Slots : unsigned(selected));
    if (o.result == town::Result::Ok) selected = -1;
    return Settle("選んだ建物を消す", o);
}
menu::Result MoveSelected() {
    unsigned x, y;
    if (!town::PlayerTile(x, y)) return Settle("選んだ建物を足元へ", {town::Result::NoPlayer});
    const auto o = town::Move(selected < 0 ? town::Slots : unsigned(selected), x, y);
    const auto r = Settle("選んだ建物を足元へ", o);
    if (o.result == town::Result::Ok && !o.pending && !o.reloaded) LightSelected();
    return r;
}
int preview_id = -1;
menu::Result TryPreview(menu::u32 id) {
    if (preview_id == int(id)) { world::Preview::Hide(&preview_id); preview_id = -1; return menu::Result::Ok; }
    unsigned x, y;
    if (!town::PlayerTile(x, y)) return menu::Result::NotReady;
    if (!world::Preview::Show(&preview_id, std::uint16_t(id), x, y)) return menu::Result::Busy;
    preview_id = int(id);
    return menu::Result::Ok;
}
menu::Result RebuildCollision() { return Settle("当たり判定を作り直す", town::Rebuild()); }
menu::Result ShowCapacity() {
    const auto c = town::ReadCapacity();
    if (!c.valid) { OSD::Notify("設置の残り: 村の屋外ではありません", CTRPluginFramework::Color::Red); return menu::Result::NotReady; }
    // 親ヒープの空きは、役場・店を置く前に残す余裕を引いて出す（負なら置けない）。
    const long room = long(c.parent_free) - long(town::rules::ParentReserve);
    OSD::Notify("設置上限 " + std::to_string(c.used) + "/" + std::to_string(c.slots) + "・新しい種類 あと " +
                std::to_string(c.kinds_left) + "・空き " + std::to_string(room / 1024) + "/" +
                std::to_string(c.parent_total / 1024) + " KB");
    return menu::Result::Ok;
}

#endif
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::TownWorksEditor, menu::Mode{.open = editor::Open, .step = editor::Step, .close = editor::Close}),
#ifdef GOHAN_DEV
    GOHAN_ITEM(menu::MenuId::DevWorksPlace, menu::Trigger{.run_with = PlaceHere}),
    GOHAN_ITEM(menu::MenuId::DevWorksNearest, menu::Trigger{.run = PickNearest}),
    GOHAN_ITEM(menu::MenuId::DevWorksRemove, menu::Trigger{.run = RemoveSelected}),
    GOHAN_ITEM(menu::MenuId::DevWorksMove, menu::Trigger{.run = MoveSelected}),
    GOHAN_ITEM(menu::MenuId::DevWorksHighlight, menu::Patch{.set = SetLit, .is_active = IsLit}),
    GOHAN_ITEM(menu::MenuId::DevWorksPreview, menu::Trigger{.run_with = TryPreview}),
    GOHAN_ITEM(menu::MenuId::DevWorksRebuild, menu::Trigger{.run = RebuildCollision}),
    GOHAN_ITEM(menu::MenuId::DevWorksCapacity, menu::Trigger{.run = ShowCapacity}),
#endif
};

bool Wire() { return editor::Wire(); }
void Shutdown() {
    editor::Shutdown();
    if (watching) core::frame::Global().Remove(Watch);
    watching = false;
    world::Highlight::Clear();
    lit = false;
}
const core::Feature feature{"public_works", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace

const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::public_works
