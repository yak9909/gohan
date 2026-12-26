#include "features/player_switch/player_switch.hpp"
#include "core/frame.hpp"
#include "core/utf.hpp"
#include "game/player_switch.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include <iterator>
#include <string>
#include <vector>

namespace gohan::features::player_switch {
namespace {
namespace swap = game::player_switch;
constexpr const char *Title = "プレイヤーを切り替える";
bool wired = false, picking = false;
std::vector<unsigned> residents; // 行ごとの住人の番号。最後の行は「やめる」
std::string target;

const char *Text(swap::Reason why) {
    using swap::Reason;
    switch (why) {
    case Reason::Room: return "村の屋外で使ってください";
    case Reason::Moving: return "部屋の移動が終わってから使ってください";
    case Reason::Online: return "通信中は切り替えられません";
    case Reason::Backup: return "持ち物か服を一時的に預けている間は切り替えられません";
    case Reason::Files: return "手紙やデザインのデータを開いている間は切り替えられません";
    case Reason::Friends: return "ベストフレンドのデータが読み込まれていません";
    case Reason::FriendsChanged: return "ベストフレンドのデータに、保存していない変更があります";
    case Reason::Saving: return "セーブが終わってから使ってください";
    case Reason::Same: return "今のプレイヤーです";
    case Reason::Missing: return "その住人はいません";
    case Reason::Late: return "切り替える前に部屋の移動が進みました";
    default: return "部屋の移動を始められませんでした";
    }
}
menu::Result Pick() {
    auto &panel = ui::native_panels::Choices();
    if (!wired) return menu::Result::Unsupported;
    if (picking) { panel.Close(); picking = false; return menu::Result::Ok; }
    if (ui::native_panels::Catalog().InUse() || panel.InUse() || swap::At() != swap::Stage::Idle) return menu::Result::Busy;
    std::vector<std::u16string> rows;
    residents.clear();
    for (unsigned i = 0; i < swap::Residents; ++i) {
        const auto who = swap::Read(i);
        if (!who.exists) continue;
        char16_t name[game::ChoiceList::RowChars + 1];
        core::ToUtf16(who.current ? who.name + "（今）" : who.name, name, std::size(name));
        rows.emplace_back(name);
        residents.push_back(i);
    }
    rows.emplace_back(u"やめる");
    const int cancel = int(rows.size()) - 1;
    if (!panel.Show(std::move(rows), cancel)) return menu::Result::Busy;
    picking = true;
    return menu::Result::Ok;
}
void StepPick() {
    auto &panel = ui::native_panels::Choices();
    if (!picking) return;
    const int row = panel.Content().TakeDecision();
    if (row < 0) {
        if (panel.InUse()) return;
        picking = false; // 出せなかった
        if (const char *why = panel.Content().Failure(); *why) menu::PostText(Title, why, true);
        return;
    }
    panel.Close();
    picking = false;
    if (unsigned(row) >= residents.size()) return; // やめる
    const unsigned resident = residents[unsigned(row)];
    target = swap::Read(resident).name;
    if (const auto why = swap::Request(resident); why != swap::Reason::None) menu::PostText(Title, Text(why), true);
}
void Step() {
    if (!wired) return;
    StepPick();
    switch (swap::Step()) {
    case swap::Event::None: break;
    case swap::Event::Done: menu::PostText(Title, (target + "に替わりました").c_str()); break;
    case swap::Event::Cancelled: menu::PostText(Title, (std::string("前の人のままです。") + Text(swap::Why())).c_str(), true); break;
    case swap::Event::LoadFailed: menu::PostText(Title, "ベストフレンドのデータを読めませんでした。セーブせずに終了してください", true); break;
    }
}
bool Wire() {
    wired = swap::Wire(); // 使えない版では、その項目だけが「対応していない」になる
    const auto r = core::frame::Global().Add(Step, 48).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() { core::frame::Global().Remove(Step); wired = false; }
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::PlayerSwitch, menu::Trigger{.run = Pick})};
const core::Feature feature{"player_switch", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::player_switch
