#include "features/reactions_unlocks/reactions_unlocks.hpp"
#include "core/frame.hpp"
#include "game/no_player_push.hpp"
#include "game/reaction_book.hpp"
#include "game/reaction_exit.hpp"
#include "game/bottom_screen.hpp"
#include "game/unlock_boat.hpp"
#include "game/unlock_book.hpp"
#include "game/unlock_catalog.hpp"
#include "game/unlock_machine.hpp"
#include "game/unlock_save_guard.hpp"
#include "game/unlock_songs.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panels.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gohan;
namespace panels = ui::native_panels;
namespace feature = features::reactions_unlocks;
namespace exit_book = game::reaction_exit;
namespace guard = game::unlock_save_guard;
namespace {
unsigned person = 1, saves = 0, attempted = 0;
bool safe = true, allowed = true, pushOn = false, reactionOn = false, stopped = false;
ui::LeaseStatus lease;
bool menuIdle = true, fieldReady = true;
guard::Refusal refusal = guard::Refusal::None;
exit_book::State closeState = exit_book::State::Clear;
unsigned closeCalls = 0;
std::string message;
game::unlock_book::Kind bookKind = game::unlock_book::Kind::All;
bool fillValue = true;
void Frame() { core::frame::Dispatch(); }
void Decide(int row) { panels::Choices().Content().decision = row; Frame(); }
void Drain() {
    auto &panel = panels::Choices();
    assert(panel.leaving);
    const auto count = panel.shows;
    Frame(); assert(panel.shows == count);
    panel.Drain(); Frame();
}
const menu::Bound &Binding(menu::MenuId id) {
    for (const auto &b : feature::Bindings()) if (b.item == static_cast<menu::u16>(id)) return b;
    assert(false); return feature::Bindings().front();
}
menu::Result Open(menu::MenuId id) {
    const auto result = Binding(id).trigger.run();
    if (result == menu::Result::Told) Frame();
    return result;
}
template<class Owner> game::Result Save(const Owner &owner, const Owner &current) {
    ++attempted;
    if (owner != current || !safe) return game::Result::NotReady;
    ++saves; return game::Result::Ok;
}
}
namespace gohan::menu {
bool PostText(const char *, const char *text, bool) { message = text; return true; }
}
namespace gohan::ui::bottom_screen_lease {
LeaseStatus Status() { return lease; }
}
namespace gohan::game {
void BottomScreenWait(unsigned) {}
BottomScreenSnapshot ReadBottomScreen() { BottomScreenSnapshot s; s.field_ready = fieldReady; return s; }
}
namespace gohan::game::unlock_save_guard {
bool Wire() { return true; }
void Shutdown() {}
Refusal Check(Phase phase) {
    if (refusal != Refusal::None) return refusal;
    if (!allowed) return Refusal::Online;
    if (!safe) return Refusal::Person;
    return phase == Phase::Commit && !menuIdle ? Refusal::Menu : Refusal::None;
}
}
namespace gohan::game::reaction_exit {
State Close(Session &) { ++closeCalls; return closeState; }
}
namespace gohan::game::reaction_book {
bool Wire() { return true; }
void Shutdown() { reactionOn = false; }
bool SetEnabled(bool on) { reactionOn = on; return true; }
bool Enabled() { return reactionOn; }
void StopForExit() { reactionOn = false; stopped = true; }
}
namespace gohan::game::no_player_push {
Result Wire() { return Result::Ok; }
void Shutdown() { pushOn = false; }
Result Set(bool on) { pushOn = on; return Result::Ok; }
bool IsApplied() { return pushOn; }
}
namespace gohan::game::unlock_machine {
bool Wire() { return true; }
void Shutdown() {}
Owner Capture() { return safe ? Owner{10, person, 12, 13, 14, 0, 15, 16} : Owner{}; }
Result Unlock(const Owner &owner) { return Save(owner, Capture()); }
}
namespace gohan::game::unlock_boat {
bool Wire() { return true; }
void Shutdown() {}
Owner Capture() { return safe ? Owner{10, person, 12, 13, 14, 0, 15, 16} : Owner{}; }
Result Unlock(const Owner &owner) { return Save(owner, Capture()); }
}
namespace gohan::game::unlock_catalog {
bool Wire() { return true; }
void Shutdown() {}
Owner Capture() { return safe ? Owner{10, person, 13, 12, 14, 15, 16, 0} : Owner{}; }
Result Unlock(const Owner &owner) { return Save(owner, Capture()); }
}
namespace gohan::game::unlock_songs {
bool Wire() { return true; }
void Shutdown() {}
Owner Capture() { return safe ? Owner{10, person, 14, 13, 12, 0, 15, 16} : Owner{}; }
Result SetAll(const Owner &owner, bool fill) { fillValue = fill; return Save(owner, Capture()); }
}
namespace gohan::game::unlock_book {
bool Wire() { return true; }
void Shutdown() {}
bool Capture(Identity &out) { out = safe ? Identity{10, person, 13, 12, 14, 15, 16, 0} : Identity{}; return safe; }
Result Apply(const Identity &owner, Kind kind, bool fill) {
    bookKind = kind; fillValue = fill; Identity now{}; Capture(now); return Save(owner, now);
}
}
int main() {
    using Id = menu::MenuId;
    const auto &f = feature::Feature();
    assert(feature::Bindings().size() == 7 && f.Wire()); Frame();
    assert(!pushOn && !reactionOn && !saves);
    const auto &reaction = Binding(Id::PlayerReactionBook).patch;
    const auto &push = Binding(Id::PlayerNoPush).patch;
    assert(reaction.set(true) == menu::Result::Ok && reaction.is_active());
    assert(push.set(true) == menu::Result::Ok && push.is_active());
    assert(reaction.set(false) == menu::Result::Ok && !reaction.is_active());
    assert(push.set(false) == menu::Result::Ok && !push.is_active());

    auto &panel = panels::Choices();
    panels::Catalog().used = true; assert(Open(Id::ItemsUnlockCatalog) == menu::Result::Busy);
    panels::Catalog().used = false; allowed = false;
    assert(Open(Id::ItemsUnlockCatalog) == menu::Result::Told && !panel.used);
    assert(message.find("通信") != std::string::npos);
    allowed = true; refusal = guard::Refusal::Saving;
    assert(Open(Id::PlayerBook) == menu::Result::Told && !panel.used && message.find("セーブ") != std::string::npos);
    refusal = guard::Refusal::None;
    // 帳の退場前はリースを借りない。帳から戻ったタブの復帰も待つ。
    closeState = exit_book::State::Waiting; menuIdle = fieldReady = false;
    assert(Open(Id::PlayerSongs) == menu::Result::Told && !panel.used);
    Frame(); assert(!panel.used && closeCalls >= 2);
    closeState = exit_book::State::Clear; Frame(); assert(!panel.used);
    fieldReady = menuIdle = true; Frame(); assert(panel.used);
    Decide(panel.cancel); Drain(); assert(!attempted);
    closeState = exit_book::State::Unsupported;
    assert(Open(Id::ItemsUnlockCatalog) == menu::Result::Told && !panel.used);
    assert(message.find("リアクション帳") != std::string::npos);
    closeState = exit_book::State::Waiting;
    assert(Open(Id::TownUnlockMachine) == menu::Result::Told && !panel.used);
    ++person; Frame(); assert(!panel.used && !attempted);
    closeState = exit_book::State::Clear;
    fieldReady = false;
    assert(Open(Id::TownUnlockMachine) == menu::Result::Told && !panel.used);
    Frame(); assert(!panel.used); // 帳がまだ公開されていない入場途中
    fieldReady = true; Frame(); assert(panel.used);
    Decide(panel.cancel); Drain(); assert(!attempted);
    // 拒否と取消、別機能の二重要求は書かない。
    assert(Open(Id::ItemsUnlockCatalog) == menu::Result::Told && panel.cancel == 1);
    assert(Open(Id::PlayerBook) == menu::Result::Busy);
    Decide(1); Drain(); assert(!saves && !attempted);
    // 本人を捕捉した時から替わった場合は、適用側でも拒否する。
    assert(Open(Id::ItemsUnlockCatalog) == menu::Result::Told);
    ++person; Decide(0); Drain(); assert(!saves && attempted == 1);
    assert(Open(Id::ItemsUnlockCatalog) == menu::Result::Told);
    Decide(0); assert(!saves); Drain(); assert(saves == 1);
    // 村の共通装置を含むミシン、船は本人ごとの専用呼出。
    assert(Open(Id::TownUnlockMachine) == menu::Result::Told);
    assert(panel.lines[0] == u"村と自分のミシン解放");
    Decide(0); Drain(); assert(saves == 2);
    assert(Open(Id::GameUnlockBoat) == menu::Result::Told);
    Decide(0); Drain(); assert(saves == 3);

    assert(Open(Id::PlayerSongs) == menu::Result::Told);
    Decide(1); Drain(); assert(panel.lines[0] == u"91曲の登録を全消去" && saves == 3);
    Decide(1); Drain(); assert(saves == 3);
    assert(Open(Id::PlayerSongs) == menu::Result::Told);
    Decide(1); Drain(); Decide(0);
    lease.restored = false; lease.drained = false; panel.Drain(); Frame();
    assert(saves == 3); // 下画面の完全復帰まで保存しない
    lease.restored = lease.drained = true; Frame(); assert(saves == 4 && !fillValue);
    Frame(); assert(saves == 4);
    assert(Open(Id::PlayerBook) == menu::Result::Told);
    Decide(2); Drain(); Decide(1); Drain();
    assert(panel.lines[0] == u"海の幸の登録とサイズを消す");
    Decide(0); Drain(); assert(saves == 5 && bookKind == game::unlock_book::Kind::Seafood && !fillValue);
    // 決定後に通信状態が切り替わった場合、バックエンドにも到達させない。
    const auto oldAttempts = attempted;
    assert(Open(Id::PlayerSongs) == menu::Result::Told);
    Decide(0); Drain(); Decide(0); allowed = false; Drain(); allowed = true;
    assert(saves == 5 && attempted == oldAttempts && message.find("通信") != std::string::npos);
    assert(Open(Id::GameUnlockBoat) == menu::Result::Told);
    Decide(0); menuIdle = false; Drain(); menuIdle = true;
    assert(saves == 5 && attempted == oldAttempts && message.find("画面") != std::string::npos);
    closeState = exit_book::State::Waiting;
    assert(Open(Id::GameUnlockBoat) == menu::Result::Told && !panel.used);
    for (unsigned i = 0; i < 300; ++i) Frame();
    assert(!panel.used && saves == 5 && attempted == oldAttempts);
    closeState = exit_book::State::Clear;
    // 自分の窓の退場直後に他の機能が開いた一覧の決定を奪わない。
    assert(Open(Id::PlayerSongs) == menu::Result::Told);
    Decide(1); panel.Drain(); assert(panel.Show({u"other", u"cancel"}, 1));
    const auto closes = panel.closes;
    panel.Content().decision = 0; Frame();
    assert(panel.used && panel.closes == closes && panel.Content().decision == 0 && saves == 5);
    panel.Drain();
    assert(Open(Id::GameUnlockBoat) == menu::Result::Told);
    panel.waiting = true; for (unsigned i = 0; i < 300; ++i) Frame();
    assert(panel.leaving && saves == 5); panel.Drain();
    // 終了通知直前に最終決定があっても、未適用なら破棄。
    assert(Open(Id::GameUnlockBoat) == menu::Result::Told);
    Decide(0); assert(push.set(true) == menu::Result::Ok); feature::StopForExit();
    assert(stopped && !pushOn); Drain(); assert(saves == 5);
    assert(Open(Id::GameUnlockBoat) == menu::Result::NotReady);
    f.Shutdown(); Frame(); assert(!pushOn && !reactionOn && saves == 5);
    std::puts("unlock menu binding, owner, clear confirmation, retirement, generation and exit: OK");
}