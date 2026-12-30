#include "features/reactions_unlocks/reactions_unlocks.hpp"
#include "features/reactions_unlocks/flow.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/no_player_push.hpp"
#include "game/reaction_book.hpp"
#include "game/reaction_exit.hpp"
#include "game/unlock_boat.hpp"
#include "game/unlock_book.hpp"
#include "game/unlock_catalog.hpp"
#include "game/unlock_machine.hpp"
#include "game/unlock_songs.hpp"
#include "game/unlock_save_guard.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include <string>
#include <vector>

namespace gohan::features::reactions_unlocks {
namespace {
namespace reaction = game::reaction_book;
namespace push = game::no_player_push;
namespace machine = game::unlock_machine;
namespace boat = game::unlock_boat;
namespace catalog = game::unlock_catalog;
namespace songs = game::unlock_songs;
namespace book = game::unlock_book;
namespace panels = ui::native_panels;
namespace guard = game::unlock_save_guard;
namespace reaction_exit = game::reaction_exit;
constexpr unsigned MaxWait = 300;
core::Signal running, stopping;
core::SpinMutex gate;
struct TryGuard {
    bool locked = gate.TryLock();
    ~TryGuard() { if (locked) gate.Unlock(); }
};
bool saveReady = false, reactionReady = false, pushReady = false, machineReady = false, catalogReady = false,
     songsReady = false, bookReady = false, boatReady = false;
Flow flow;
machine::Owner machineOwner{};
boat::Owner boatOwner{};
catalog::Owner catalogOwner{};
songs::Owner songsOwner{};
book::Identity bookOwner{};
bool shown = false, starting = false;
reaction_exit::Session reactionSession;
std::uint32_t serial = 0;
unsigned waited = 0;
constexpr const char *Title(Kind kind) {
    switch (kind) {
    case Kind::Machine: return "ミシン解放";
    case Kind::Catalog: return "カタログ解放";
    case Kind::Songs: return "音楽リスト";
    case Kind::Book: return "図鑑リスト";
    case Kind::Boat: return "かっぺいの船";
    default: return "登録・解放";
    }
}
void Finish() {
    auto &panel = panels::Choices();
    if (shown && panel.Generation() == serial) panel.Close();
    shown = starting = false; reactionSession = {}; serial = 0; waited = 0; flow.Reset();
    machineOwner = {}; boatOwner = {}; catalogOwner = {}; songsOwner = {}; bookOwner = {};
}
void Failed(const char *message) {
    menu::PostText(Title(flow.Selected()), message, true);
    Finish();
}
bool Free() {
    const auto lease = ui::bottom_screen_lease::Status();
    return !lease.requested && !lease.hidden && !lease.restoring && lease.restored && lease.drained && !lease.stopping &&
        !panels::Choices().InUse() && !panels::Catalog().InUse();
}
bool Show() {
    if (!Free()) return false;
    const auto rows = flow.Describe();
    std::vector<std::u16string> lines;
    lines.reserve(rows.count);
    for (unsigned i = 0; i < rows.count; ++i) lines.emplace_back(rows.lines[i]);
    auto &panel = panels::Choices();
    if (!rows.count || !panel.Show(std::move(lines), rows.Cancel())) return false;
    serial = panel.Generation(); shown = true; waited = 0;
    return true;
}
bool Ready(Kind kind) {
    if (!saveReady) return false;
    switch (kind) {
    case Kind::Machine: return machineReady;
    case Kind::Catalog: return catalogReady;
    case Kind::Songs: return songsReady;
    case Kind::Book: return bookReady;
    case Kind::Boat: return boatReady;
    default: return false;
    }
}
template<class Owner> bool CaptureOwner(Owner &owner, const Owner &now, bool same) {
    if (!now || (same && owner != now)) return false;
    if (!same) owner = now;
    return true;
}
bool Capture(Kind kind, bool same = false) {
    switch (kind) {
    case Kind::Machine: return CaptureOwner(machineOwner, machine::Capture(), same);
    case Kind::Catalog: return CaptureOwner(catalogOwner, catalog::Capture(), same);
    case Kind::Songs: return CaptureOwner(songsOwner, songs::Capture(), same);
    case Kind::Book: {
        book::Identity now{};
        if (!book::Capture(now) || !now.Valid() || (same && bookOwner != now)) return false;
        if (!same) bookOwner = now;
        return true;
    }
    case Kind::Boat: return CaptureOwner(boatOwner, boat::Capture(), same);
    default: return false;
    }
}
book::Kind BookKind(Category value) {
    switch (value) {
    case Category::Insects: return book::Kind::Insects;
    case Category::Fish: return book::Kind::Fish;
    case Category::Seafood: return book::Kind::Seafood;
    case Category::All: return book::Kind::All;
    }
    return book::Kind::All;
}
game::Result Apply() {
    switch (flow.Selected()) {
    case Kind::Machine: return machine::Unlock(machineOwner);
    case Kind::Catalog: return catalog::Unlock(catalogOwner);
    case Kind::Songs: return songs::SetAll(songsOwner, flow.Fill());
    case Kind::Book: return book::Apply(bookOwner, BookKind(flow.BookCategory()), flow.Fill());
    case Kind::Boat: return boat::Unlock(boatOwner);
    default: return game::Result::NotReady;
    }
}
template<Kind kind> menu::Result Open() {
    TryGuard lock;
    if (!lock.locked || !running.Get() || stopping.Get()) return menu::Result::NotReady;
    if (!Ready(kind)) return menu::Result::Unsupported;
    if (flow.At() != Stage::Idle) {
        if (flow.Selected() != kind) return menu::Result::Busy;
        Finish();
        return menu::Result::Told;
    }
    if (!Free()) return menu::Result::Busy;
    const auto why = guard::Check(guard::Phase::Capture);
    if (why != guard::Refusal::None || !Capture(kind)) {
        menu::PostText(Title(kind), guard::ReasonText(why == guard::Refusal::None ? guard::Refusal::Unavailable : why), true);
        return menu::Result::Told;
    }
    // 画面の貸出前にゲームフレームから純正帳の退場を進める。
    flow.Begin(kind); starting = true; serial = panels::Choices().Generation(); waited = 0;
    // 選択しただけでは成功通知・保存を行わない。
    return menu::Result::Told;
}
void Step() {
    if (!running.Get()) return;
    TryGuard lock;
    if (!lock.locked || !running.Get() || flow.At() == Stage::Idle) return;
    if (stopping.Get()) { Finish(); return; }
    auto &panel = panels::Choices();
    // 別の機能が既存窓の退場後に次を開いた場合、そちらの決定を読まない。
    if ((serial || starting) && panel.Generation() != serial) { Failed("別の画面が開いたため中止しました"); return; }
    if (starting) {
        if (!Free()) { Failed("別の画面が開いたため中止しました"); return; }
        const auto why = guard::Check(guard::Phase::Capture);
        if (why != guard::Refusal::None) { Failed(guard::ReasonText(why)); return; }
        if (!Capture(flow.Selected(), true)) { Failed(guard::ReasonText(guard::Refusal::Person)); return; }
        {
            const auto state = reaction_exit::Close(reactionSession);
            if (state == reaction_exit::State::Unsupported) { Failed("リアクション帳を閉じてから使ってください"); return; }
            if (state == reaction_exit::State::Waiting) {
                if (++waited >= MaxWait) Failed("リアクション帳が閉じなかったため中止しました");
                return;
            }
        }
        // 帳がまだ生成されていない時も、純正のタブ・地図が操作可能になるまで貸し出さない。
        // 帳以外の純正入力を勝手に閉じない。
        if (!game::ReadBottomScreen().field_ready) {
            if (++waited >= MaxWait) Failed("画面が戻らないため中止しました");
            return;
        }
        if (Show()) starting = false;
        else if (++waited >= MaxWait) Failed("一覧を出せませんでした");
        return;
    }
    if (shown) {
        const int row = panel.Content().TakeDecision();
        if (row < 0) {
            if (!panel.InUse()) { Failed("一覧を出せませんでした"); return; }
            if (panel.Waiting()) {
                if (++waited >= MaxWait) Failed("一覧を出せませんでした");
            } else waited = 0;
            return;
        }
        const auto next = flow.Decide(row);
        panel.Close(); shown = false; waited = 0;
        if (next == Next::Cancel) Finish();
        return;
    }
    // 退場と純正下画面の復帰を待つ。最後の決定から適用までは、他の画面を開け直さない。
    if (!Free()) {
        if (++waited >= MaxWait) Failed("画面が戻らないため中止しました");
        return;
    }
    if (!game::ReadBottomScreen().field_ready) {
        if (++waited >= MaxWait) Failed("画面が戻らないため中止しました");
        return;
    }
    if (flow.At() == Stage::Commit) {
        const auto kind = flow.Selected();
        if (stopping.Get()) { Finish(); return; }
        const auto why = guard::Check(guard::Phase::Commit);
        if (why != guard::Refusal::None) { Failed(guard::ReasonText(why)); return; }
        const auto result = Apply();
        Finish();
        menu::PostText(Title(kind), result == game::Result::Ok ? "変更しました。通常のセーブで保存されます" :
            result == game::Result::NotReady ? "本人か村の状態が変わったため中止しました" :
            "変更できませんでした。結果を確認してください", result != game::Result::Ok);
    } else {
        const auto why = guard::Check(guard::Phase::Commit);
        if (why != guard::Refusal::None) { Failed(guard::ReasonText(why)); return; }
        if (!Capture(flow.Selected(), true)) { Failed(guard::ReasonText(guard::Refusal::Person)); return; }
        if (!Show() && ++waited >= MaxWait) Failed("確認を出せませんでした");
    }
}
menu::Result SetReaction(bool on) {
    TryGuard lock;
    if (!lock.locked || stopping.Get() || !running.Get()) return menu::Result::NotReady;
    return !reactionReady ? menu::Result::Unsupported :
        reaction::SetEnabled(on) ? menu::Result::Ok : menu::Result::NotReady;
}
bool ReactionEnabled() { TryGuard lock; return lock.locked && reactionReady && !stopping.Get() && reaction::Enabled(); }
menu::Result SetPush(bool on) {
    TryGuard lock;
    if (!lock.locked || stopping.Get() || !running.Get()) return menu::Result::NotReady;
    return pushReady ? menu::FromGame(push::Set(on)) : menu::Result::Unsupported;
}
bool PushEnabled() { TryGuard lock; return lock.locked && pushReady && !stopping.Get() && push::IsApplied(); }
void StopBackends() {
    if (saveReady) game::unlock_save_guard::Shutdown();
    saveReady = false;
    if (boatReady) boat::Shutdown();
    if (bookReady) book::Shutdown();
    if (songsReady) songs::Shutdown();
    if (catalogReady) catalog::Shutdown();
    if (machineReady) machine::Shutdown();
    if (pushReady) push::Shutdown();
    if (reactionReady) reaction::Shutdown();
    reactionReady = pushReady = machineReady = catalogReady = songsReady = bookReady = boatReady = false;
}
bool Wire() {
    TryGuard lock;
    if (!lock.locked || stopping.Get()) return false;
    if (running.Get()) return true;
    reactionReady = reaction::Wire();
    pushReady = push::Wire() == game::Result::Ok;
    saveReady = game::unlock_save_guard::Wire();
    machineReady = machine::Wire();
    catalogReady = catalog::Wire();
    songsReady = songs::Wire();
    bookReady = book::Wire();
    boatReady = boat::Wire();
    const auto change = core::frame::Global().Add(Step, 121).result;
    if (change != core::frame::Result::Queued && change != core::frame::Result::Unchanged) {
        StopBackends(); return false;
    }
    if (stopping.Get()) reaction::StopForExit();
    running.Set();
    return true;
}
void Shutdown() {
    StopForExit();
    running.Set(false);
    // 進行中の適用を他スレッドから破棄しない。終了通知自体では同期停止を呼ばない。
    for (unsigned n = 0; n < 100; ++n) {
        TryGuard lock;
        if (lock.locked) {
            Finish();
            for (unsigned attempt = 0; attempt < 32; ++attempt) {
                const auto result = core::frame::Global().Remove(Step).result;
                if (result == core::frame::Result::Queued || result == core::frame::Result::Unchanged) break;
                if (attempt != 31) game::BottomScreenWait(1);
            }
            StopBackends();
            return;
        }
        game::BottomScreenWait(1);
    }
}
const menu::Bound bindings[]{
    GOHAN_ITEM(menu::MenuId::PlayerReactionBook, menu::Patch{.set = SetReaction, .is_active = ReactionEnabled}),
    GOHAN_ITEM(menu::MenuId::PlayerNoPush, menu::Patch{.set = SetPush, .is_active = PushEnabled}),
    GOHAN_ITEM(menu::MenuId::TownUnlockMachine, menu::Trigger{.run = Open<Kind::Machine>}),
    GOHAN_ITEM(menu::MenuId::ItemsUnlockCatalog, menu::Trigger{.run = Open<Kind::Catalog>}),
    GOHAN_ITEM(menu::MenuId::PlayerSongs, menu::Trigger{.run = Open<Kind::Songs>}),
    GOHAN_ITEM(menu::MenuId::PlayerBook, menu::Trigger{.run = Open<Kind::Book>}),
    GOHAN_ITEM(menu::MenuId::GameUnlockBoat, menu::Trigger{.run = Open<Kind::Boat>}),
};
const core::Feature feature{"reactions_unlocks", Wire, Shutdown, core::ShutdownStage::GameHooks};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
void StopForExit() {
    stopping.Set();
    reaction::StopForExit(); // コールバックの新規差し替えを停止。フレーム同期はしない。
    TryGuard lock;
    // 停止通知では所有枠を返さず、取得できた場合だけ押し出しの1語を原状へ戻す。
    if (lock.locked && pushReady) push::Set(false);
}
} // namespace gohan::features::reactions_unlocks