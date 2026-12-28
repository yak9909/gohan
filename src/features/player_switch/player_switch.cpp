#include "features/player_switch/player_switch.hpp"
#include "features/player_switch/pick_flow.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/reaction_exit.hpp"
#include "core/utf.hpp"
#include "game/player_switch.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include <iterator>
#include <string>
#include <vector>

namespace gohan::features::player_switch {
namespace {
namespace swap = game::player_switch;
constexpr const char *Title = "プレイヤーを切り替える";
core::Signal wired, stopping;
core::SpinMutex gate;
struct TryGuard {
    bool locked = gate.TryLock();
    ~TryGuard() { if (locked) gate.Unlock(); }
};
PickFlow flow;
game::reaction_exit::Session bookExit;
unsigned current = swap::Residents;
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
bool Free() {
    const auto lease = ui::bottom_screen_lease::Status();
    return !lease.requested && !lease.hidden && !lease.restoring && lease.restored && lease.drained && !lease.stopping &&
        !ui::native_panels::Catalog().InUse() && !ui::native_panels::Choices().InUse();
}
bool FieldReady() {
    const auto screen = game::ReadBottomScreen();
    return screen.field_ready && screen.tabs_present && !screen.menu_open;
}
void Finish() {
    auto &panel = ui::native_panels::Choices();
    if (flow.Generation() && panel.Generation() == flow.Generation() && panel.InUse()) panel.Close();
    flow.Reset(); bookExit = {};
    residents.clear();
}
void Failed(const char *message) {
    Finish();
    menu::PostText(Title, message, true);
}
menu::Result Pick() {
    TryGuard lock;
    if (!lock.locked || stopping.Get() || !wired.Get()) return menu::Result::Unsupported;
    if (flow.At() != PickStage::Idle) { Finish(); return menu::Result::Ok; }
    if (!Free() || swap::At() != swap::Stage::Idle) return menu::Result::Busy;
    // この入口からゲームのアクターを変更しない。次のゲームフレームで帳を閉じる。
    bookExit = {}; flow.Begin();
    return menu::Result::Ok;
}
bool Show() {
    auto &panel = ui::native_panels::Choices();
    std::vector<std::u16string> rows;
    residents.clear();
    current = swap::Residents;
    for (unsigned i = 0; i < swap::Residents; ++i) {
        const auto who = swap::Read(i);
        if (!who.exists) continue;
        if (who.current) current = i;
        char16_t name[game::ChoiceList::RowChars + 1];
        core::ToUtf16(who.current ? who.name + "（今）" : who.name, name, std::size(name));
        rows.emplace_back(name);
        residents.push_back(i);
    }
    if (current == swap::Residents) return false;
    rows.emplace_back(u"やめる");
    const int cancel = int(rows.size()) - 1;
    if (!panel.Show(std::move(rows), cancel)) return false;
    flow.Shown(panel.Generation());
    return true;
}
void StepPick() {
    auto &panel = ui::native_panels::Choices();
    switch (flow.At()) {
    case PickStage::Idle: return;
    case PickStage::Preparing: {
        const bool free = Free();
        // 他の機能が画面を借りている間は帳の終了要求も出さない。
        const auto native = free ? game::reaction_exit::Close(bookExit) : game::reaction_exit::State::Unsupported;
        switch (flow.Prepare(native, free, FieldReady())) {
        case PickAction::Show: if (!Show()) Failed("一覧を出せませんでした"); break;
        case PickAction::Reject: Failed("今のリアクション帳を閉じられません"); break;
        case PickAction::Changed: Failed("別の画面が開いたため中止しました"); break;
        case PickAction::Timeout: Failed("下画面が戻らないため中止しました"); break;
        default: break;
        }
        return;
    }
    case PickStage::Choosing: {
        if (!game::reaction_exit::SameOwner(bookExit)) { Failed("住人の状態が変わったため中止しました"); return; }
        if (panel.Generation() != flow.Generation()) { Failed("別の画面が開いたため中止しました"); return; }
        const int row = panel.Content().TakeDecision();
        if (row >= 0) {
            if (unsigned(row) >= residents.size()) { Finish(); return; } // やめる
            flow.Selected(residents[unsigned(row)]);
            panel.Close();
            return;
        }
        const auto action = flow.Choose(panel.Generation(), panel.InUse(), panel.Waiting());
        if (action == PickAction::Reject || action == PickAction::Timeout) {
            const char *why = panel.Content().Failure();
            Failed(*why ? why : "一覧を出せませんでした");
        }
        return;
    }
    case PickStage::Returning:
        if (!game::reaction_exit::SameOwner(bookExit)) { Failed("住人の状態が変わったため中止しました"); return; }
        switch (flow.Returned(panel.Generation(), Free(), FieldReady())) {
        case PickAction::Request: {
            const unsigned resident = flow.Resident();
            const auto before = swap::Read(current);
            const auto next = swap::Read(resident);
            Finish(); // 一覧・貸し出しは全て返した後。部屋を移動しても下画面が置き去りにならない。
            if (!before.exists || !before.current || !next.exists) {
                menu::PostText(Title, "住人の状態が変わったため中止しました", true);
                return;
            }
            target = next.name;
            if (const auto why = swap::Request(resident); why != swap::Reason::None) menu::PostText(Title, Text(why), true);
            break;
        }
        case PickAction::Changed: Failed("別の画面が開いたため中止しました"); break;
        case PickAction::Timeout: Failed("下画面が戻らないため中止しました"); break;
        default: break;
        }
        return;
    }
}
void Step() {
    if (!wired.Get()) return;
    TryGuard lock;
    if (!lock.locked || !wired.Get()) return;
    if (stopping.Get()) { Finish(); return; }
    StepPick();
    switch (swap::Step()) {
    case swap::Event::None: break;
    case swap::Event::Done: menu::PostText(Title, (target + "に替わりました").c_str()); break;
    case swap::Event::Cancelled: menu::PostText(Title, (std::string("前の人のままです。") + Text(swap::Why())).c_str(), true); break;
    case swap::Event::LoadFailed: menu::PostText(Title, "ベストフレンドのデータを読めませんでした。セーブせずに終了してください", true); break;
    }
}
bool Wire() {
    stopping.Set(false); wired.Set(swap::Wire()); // 使えない版では、その項目だけが「対応していない」になる
    const auto r = core::frame::Global().Add(Step, 48).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() {
    stopping.Set();
    // 画面の後片付け自体は native_panels の終了処理も行う。
    {
        TryGuard lock;
        if (lock.locked) Finish();
    }
    wired.Set(false);
    core::frame::Global().Remove(Step);
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::PlayerSwitch, menu::Trigger{.run = Pick})};
const core::Feature feature{"player_switch", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::player_switch
