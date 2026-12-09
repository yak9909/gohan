#include "features/public_works/public_works.hpp"
#include "core/frame.hpp"
#include "game/town_buildings.hpp"
#include "menu_ids.hpp"
#include "world/frame_order.hpp"
#include "world/highlight.hpp"
#include "world/preview.hpp"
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

const char *ResultText(town::Result r) {
    switch (r) {
    case town::Result::Ok: return "完了";
    case town::Result::NotInVillage: return "村の屋外ではありません";
    case town::Result::NoSaveData: return "建物表が読めません";
    case town::Result::NoPlayer: return "プレイヤーが取れません";
    case town::Result::InvalidId: return "その番号の建物はありません";
    case town::Result::NoFreeSlot: return "建物の空きがありません";
    case town::Result::NoSelection: return "建物を選んでいません";
    case town::Result::EmptySlot: return "選んだスロットに建物がありません";
    case town::Result::NoFreeStand: return "マイデザインの看板の空きがありません";
    case town::Result::TooManyKinds: return "公共事業の種類が多すぎます（ゲームが読み込める上限）";
    case town::Result::NoHeapRoom: return "建物用の空きメモリが足りません。";
    case town::Result::MapLimit: return "地図のアイコンがゲームで作れる上限を超えます";
    case town::Result::Busy: return "前の処理が終わっていません";
    }
    return "?";
}
const char *WhyText(town::ReloadWhy why) {
    switch (why) {
    case town::ReloadWhy::None: return "-";
    case town::ReloadWhy::NoManager: return "建物の管理役が取れない";
    case town::ReloadWhy::Special: return "その場で作れない特殊な建物";
    case town::ReloadWhy::SharedPoolFull: return "共有の資源枠に空きがない";
    case town::ReloadWhy::ParentHeapLow: return "建物用の親ヒープの空きが少ない";
    case town::ReloadWhy::SpawnFailed: return "生成に失敗";
    case town::ReloadWhy::ActorNotFound: return "消す実体が見つからない";
    }
    return "?";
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
    if (!c.valid) { OSD::Notify("設置の余裕: 村の屋外ではありません", CTRPluginFramework::Color::Red); return menu::Result::NotReady; }
    // 親ヒープの空きは、役場・店を置く前に残す余裕を引いて出す（負なら置けない）。
    const long room = long(c.parent_free) - long(town::rules::ParentReserve);
    OSD::Notify("設置上限 " + std::to_string(c.used) + "/" + std::to_string(c.slots) + "・新しい種類 あと " +
                std::to_string(c.kinds_left) + "・空き " + std::to_string(room / 1024) + "/" +
                std::to_string(c.parent_total / 1024) + " KB");
    return menu::Result::Ok;
}

const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevWorksPlace, menu::Trigger{.run_with = PlaceHere}),
    GOHAN_ITEM(menu::MenuId::DevWorksNearest, menu::Trigger{.run = PickNearest}),
    GOHAN_ITEM(menu::MenuId::DevWorksRemove, menu::Trigger{.run = RemoveSelected}),
    GOHAN_ITEM(menu::MenuId::DevWorksMove, menu::Trigger{.run = MoveSelected}),
    GOHAN_ITEM(menu::MenuId::DevWorksHighlight, menu::Patch{.set = SetLit, .is_active = IsLit}),
    GOHAN_ITEM(menu::MenuId::DevWorksPreview, menu::Trigger{.run_with = TryPreview}),
    GOHAN_ITEM(menu::MenuId::DevWorksRebuild, menu::Trigger{.run = RebuildCollision}),
    GOHAN_ITEM(menu::MenuId::DevWorksCapacity, menu::Trigger{.run = ShowCapacity}),
};
#endif

bool Wire() { return true; }
void Shutdown() {
    if (watching) core::frame::Global().Remove(Watch);
    watching = false;
    world::Highlight::Clear();
    lit = false;
}
const core::Feature feature{"public_works", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace

const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() {
#ifdef GOHAN_DEV
    return bindings;
#else
    return {};
#endif
}
} // namespace gohan::features::public_works
