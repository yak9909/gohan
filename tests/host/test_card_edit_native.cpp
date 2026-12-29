#include "game/card_edit.hpp"
#include "game/card_shutdown.hpp"
#include "game/card_lifecycle.hpp"
#include "game/card_register.hpp"
#include "game/card_dream.hpp"
#include "game/card_country.hpp"
#include "game/card_touch.hpp"
#include "game/player.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace gohan::game::card;
namespace {
constexpr std::uintptr_t owner = 0x12345678;
std::uintptr_t currentOwner = owner;
Field selected = Field::None, opened = Field::None;
bool hidden = false, closing = false, returning = false, healthy = true, offline = true;
bool closeReady = true, returnReady = true, touchReady = true, touchInstalled = false, touchDrain = true;
unsigned refreshCalls = 0, restoreCalls = 0;
bool displayRestoreReady = true;
unsigned availMask = 0, touchWires = 0, touchStops = 0, touchAborts = 0, touchRequests = 0, touches = 0;
struct Route {
    bool ready = true, installed = false, busy = false, finish = false, drain = true;
    bool beginOk = true, partial = false, aborted = false, stopped = false;
    unsigned wires = 0, stops = 0, aborts = 0, requests = 0, begins = 0, commits = 0, forced = 0;
    bool Wire() { ++wires; installed = ready; stopped = aborted = false; return ready; }
    void Request() { ++requests; stopped = true; }
    void Abort() {
        if (!busy) return;
        ++aborts; aborted = true;
        if (drain) busy = false;
    }
    void Shutdown() {
        assert(installed);

        ++stops;
        if (busy) { ++forced; aborted = true; busy = false; }
        installed = false;
    }
    bool Begin(Field field) {
        assert(installed && !busy && !stopped);
        ++begins; opened = field; finish = aborted = false;
        busy = beginOk || partial;
        return beginOk;
    }
    bool Step() {
        assert(installed);
        if (!busy) return true;
        if (!finish && !(aborted && drain)) return false;
        if (!aborted && !stopped && EditingEnabled()) ++commits;
        busy = false;
        return true;
    }
};
Route reg, dr, co;
void ResetFakes() {
    assert(!reg.installed && !dr.installed && !co.installed && !touchInstalled);
    reg = {}; dr = {}; co = {}; selected = opened = Field::None;
    hidden = closing = returning = false; healthy = offline = true;
    closeReady = returnReady = touchReady = touchDrain = true;
    availMask = touchWires = touchStops = touchAborts = touchRequests = touches = 0;
    currentOwner = owner; refreshCalls = restoreCalls = 0; displayRestoreReady = true;
}
bool WireEnabled() {
    if (!EditWire()) return false;
    assert(!EditingEnabled() && !EditEnabledRequested());
    return EditSetEnabled(true);
}
void Start(Field field, bool closed = true) {
    selected = field; opened = Field::None;
    closeReady = closed;
    EditStep(false);
    assert(closing && opened == Field::None);
    if (closed) EditStep(false);
}
void Stopped() {
    assert(!reg.installed && !dr.installed && !co.installed && !touchInstalled);
    assert(!reg.busy && !dr.busy && !co.busy && !hidden && !closing && !returning);
    const auto before = reg.begins + dr.begins + co.begins;
    const auto beforeTouch = touches;
    selected = Field::Dream;
    EditStep(false);
    assert(reg.begins + dr.begins + co.begins == before && touches == beforeTouch);
    const auto count = reg.stops + dr.stops + co.stops + touchStops;
    EditShutdown(); // 冪等
    assert(reg.stops + dr.stops + co.stops + touchStops == count);
}
}
namespace gohan::game::card {
bool FinishStopped(void (*finish)()) { assert(finish); finish(); return true; }
}
namespace gohan::game::clock { bool Offline() { return offline; } }
namespace gohan::game::player {
    generated::AcnlPlayerSave *LocalSave() { return reinterpret_cast<generated::AcnlPlayerSave *>(currentOwner); }
}
namespace gohan::game::card::registration {
bool Wire() { return reg.Wire(); }
void RequestShutdown() { reg.Request(); }
void Shutdown() { reg.Shutdown(); }
bool Supports(Field field) { return reg.installed && field != Field::Dream && field != Field::Country && field != Field::None; }
bool Busy() { return reg.busy; }
bool Begin(Field field, std::uintptr_t person) { assert(hidden && person == owner && !dr.busy && !co.busy); return reg.Begin(field); }
PollResult Step() { return reg.Step() ? PollResult::Finished : PollResult::Pending; }
void Abort() { reg.Abort(); }
}
namespace gohan::game::card::dream {
void RefreshDisplay() { assert(EditingEnabled()); ++refreshCalls; }
bool RestoreDisplay() { assert(!EditingEnabled()); ++restoreCalls; return displayRestoreReady; }
bool Wire() { return dr.Wire(); }
void RequestShutdown() { dr.Request(); }
void Shutdown() { dr.Shutdown(); }
bool CanBegin(std::uintptr_t person) { return dr.installed && person == owner; }
bool Busy() { return dr.busy; }
bool Begin(std::uintptr_t person) { assert(hidden && person == owner && !reg.busy && !co.busy); return dr.Begin(Field::Dream); }
PollResult Step() { return dr.Step() ? PollResult::Finished : PollResult::Pending; }
void Abort() { dr.Abort(); }
}
namespace gohan::game::card::country {
bool Wire() { return co.Wire(); }
void RequestShutdown() { co.Request(); }
void Shutdown() { co.Shutdown(); }
bool CanBegin(std::uintptr_t person) { return co.installed && person == owner; }
bool Busy() { return co.busy; }
bool Begin(std::uintptr_t person) { assert(hidden && person == owner && !reg.busy && !dr.busy); return co.Begin(Field::Country); }
PollResult Step() { return co.Step() ? PollResult::Finished : PollResult::Pending; }
void Abort() { co.Abort(); }
}
namespace gohan::game::card::touch {
bool Wire() { ++touchWires; touchInstalled = touchReady; return touchReady; }
void RequestShutdown() { ++touchRequests; }
void Shutdown() { assert(touchInstalled); ++touchStops; touchInstalled = false; hidden = closing = returning = false; }
void SetAvailable(unsigned mask) { availMask = mask; }
Field TakeSelection(std::uintptr_t &person) { ++touches; person = owner; const auto value = selected; selected = Field::None; return value; }
bool BeginClose() { closing = true; return true; }
bool Closed() { if (!closeReady) return false; closing = false; hidden = true; return true; }
bool Healthy() { return healthy; }
bool Busy() { return hidden || closing || returning; }
bool BeginReturn() { assert(hidden && !reg.busy && !dr.busy && !co.busy); returning = true; return true; }
bool Returned() { assert(returning); if (!returnReady) return false; hidden = false; returning = false; return true; }
void Abort() {
    assert(!co.busy); // 一覧の資源が残る間にカードを戻さない。
    ++touchAborts; selected = Field::None;
    if (touchDrain) hidden = closing = returning = false;
}
}
namespace {
void Toggle() {
    ResetFakes(); assert(EditWire() && availMask == 126);
    assert(!EditingEnabled() && !EditEnabledRequested());
    selected = Field::Town;
    EditStep(false); EditStep(true);
    assert(touches == 0 && touchAborts == 0 && refreshCalls == 0 && restoreCalls == 0 && !hidden && !closing && !reg.busy && !dr.busy && !co.busy);
    selected = Field::None;
    assert(EditSetEnabled(true) && EditEnabledRequested() && !EditingEnabled());
    Start(Field::Town);
    assert(EditingEnabled() && reg.busy && refreshCalls > 0);
    reg.drain = false; touchDrain = false;
    // OFF直後にONを入力しても以前のセッションは取り消した状態から再開する。
    assert(EditSetEnabled(false) && !EditingEnabled() && !EditEnabledRequested());
    assert(EditSetEnabled(true) && EditEnabledRequested() && !EditingEnabled());
    reg.finish = true;
    const unsigned touchBefore = touches;
    EditStep(false);
    assert(reg.aborts == 1 && !reg.busy && reg.commits == 0 && !EditingEnabled() && restoreCalls > 0);
    selected = Field::Dream;
    EditStep(false); assert(touches == touchBefore && !dr.busy);
    touchDrain = true; displayRestoreReady = false; EditStep(false);
    assert(!EditingEnabled() && !hidden && touches == touchBefore);
    displayRestoreReady = true; EditStep(false); assert(EditingEnabled() && !hidden);
    Start(Field::Dream); assert(dr.busy);
    dr.drain = false;
    assert(EditSetEnabled(false) && !EditingEnabled());
    dr.finish = true; EditStep(false);
    assert(!dr.busy && dr.commits == 0 && dr.aborts == 1 && !hidden);
    const auto aborts = touchAborts;
    selected = Field::Player;
    EditStep(false); EditStep(true);
    assert(touchAborts == aborts && !closing && reg.begins == 1 && dr.begins == 1);
    selected = Field::None;
    assert(EditSetEnabled(true));
    Start(Field::Birthday, false);
    assert(EditSetEnabled(false));
    EditStep(false);
    assert(!closing && !reg.busy && !EditingEnabled());
    assert(EditSetEnabled(true));
    Start(Field::Birthday);
    reg.finish = true; EditStep(false); EditStep(false); assert(returning);
    assert(EditSetEnabled(false)); EditStep(false);
    assert(!returning && !hidden && reg.commits == 1 && !EditingEnabled());
    assert(reg.requests == 0 && dr.requests == 0 && touchRequests == 0);
    assert(EditSetEnabled(true)); Start(Field::Player);
    EditRequestStop(); assert(!EditingEnabled() && !EditEnabledRequested() && !EditSetEnabled(true));
    EditShutdown(); Stopped();
}
void Normal() {
    ResetFakes(); assert(WireEnabled() && availMask == 126);
    for (unsigned repeat = 0; repeat < 2; ++repeat) for (auto field : {Field::Town, Field::Player, Field::Birthday, Field::Dream, Field::Country, Field::RegistrationDate}) {
        Start(field); assert(opened == field);
        EditStep(false); assert(!returning);
        reg.finish = dr.finish = co.finish = true;
        EditStep(false); assert(hidden);
        EditStep(false); assert(returning);
        EditStep(false); assert(!hidden);
    }
    assert(reg.begins == 8 && dr.begins == 2 && co.begins == 2 && reg.commits == 8 && dr.commits == 2 && co.commits == 2);
    selected = Field::Dream; EditStep(true); assert(!hidden);
    Start(Field::Dream); assert(dr.busy);
    offline = false; EditStep(false); assert(dr.busy && hidden);
    currentOwner = owner + 1; EditStep(false); assert(!dr.busy && dr.aborts == 1 && !hidden);
    offline = true; assert(EditStop()); EditShutdown(); Stopped();
}
void PartialBegin() {
    ResetFakes(); assert(WireEnabled());
    reg.beginOk = false; reg.partial = true; reg.drain = false;
    Start(Field::Town); assert(reg.busy && reg.begins == 1);
    reg.finish = true;
    // EditorはInputにならなかったが、実ルートは生成途中で所有している。
    EditStop();
    assert(reg.aborts != 0 && reg.commits == 0 && !reg.busy);
    EditShutdown(); Stopped();
}
void NoNewAfterStop() {
    ResetFakes(); assert(WireEnabled());
    assert(EditStop());
    const auto before = touches;
    selected = Field::Dream; EditStep(false); EditStep(false);
    assert(!hidden && !closing && !dr.busy && dr.begins == 0 && touches == before);
    EditShutdown(); Stopped();
}
void Forced(Field field) {
    ResetFakes(); assert(WireEnabled());
    Start(field); assert(reg.busy || dr.busy || co.busy);
    reg.drain = dr.drain = co.drain = touchDrain = false;
    assert(!EditStop()); assert(reg.busy || dr.busy || co.busy);
    EditShutdown(); // ここからゲームのフレームが進まない。
    assert(reg.forced + dr.forced + co.forced == 1 && reg.commits + dr.commits + co.commits == 0);
    Stopped();
}
void RequestedWithoutFrame() {
    ResetFakes(); assert(WireEnabled()); Start(Field::Birthday);
    assert(reg.busy && !dr.busy);
    reg.drain = touchDrain = false;
    EditRequestStop();
    assert(reg.requests != 0 && dr.requests != 0 && touchRequests != 0);
    // 上位スレッドから停止を要求しただけで、以後の純正決定がコミットしない状態。
    // ゲーム側のEditStop / Stepが1回も走らなくても、最後のShutdownが強制排出する。
    EditShutdown();
    assert(reg.forced == 1 && reg.commits == 0);
    Stopped();
}
void OwnerChanged() {
    ResetFakes(); assert(WireEnabled()); Start(Field::Dream);
    dr.drain = false; currentOwner = owner + 4;
    EditStep(false); assert(dr.aborts != 0 && dr.busy && dr.commits == 0);
    dr.finish = true; EditStop(); assert(dr.commits == 0);
    EditShutdown(); Stopped();
}
void ClosingAndReturning() {
    ResetFakes(); assert(WireEnabled()); Start(Field::Player, false); assert(!reg.busy);
    touchDrain = false; assert(!EditStop()); EditShutdown(); Stopped();
    ResetFakes(); assert(WireEnabled()); Start(Field::Birthday); reg.finish = true;
    EditStep(false); EditStep(false); assert(returning && !reg.busy);
    returnReady = false; touchDrain = false; assert(!EditStop()); EditShutdown(); Stopped();
}
void AddedRoutes() {
    for (auto field : {Field::Country, Field::RegistrationDate}) {
        ResetFakes(); assert(WireEnabled());
        Route &route = field == Field::Country ? co : reg;
        route.beginOk = false;
        Start(field); assert(!route.busy && route.begins == 1);
        EditStep(false); assert(returning); EditStep(false); assert(!hidden);
        route.beginOk = true;
        Start(field); assert(route.busy);
        route.drain = false;
        assert(EditSetEnabled(false) && EditSetEnabled(true) && !EditingEnabled());
        EditStep(false); assert(route.busy && route.aborted && !EditingEnabled());
        if (field == Field::Country) assert(hidden);
        route.finish = true;
        EditStep(false); assert(!route.busy && !route.commits && EditingEnabled());
        Start(field); assert(route.busy);
        route.finish = true; EditStep(false); EditStep(false); EditStep(false);
        assert(!hidden && route.commits == 1);
        EditShutdown(); Stopped();
    }
}
void Rollback() {
    ResetFakes(); dr.ready = false; assert(WireEnabled() && availMask == 110);
    selected = Field::Dream; EditStep(false); assert(!hidden && !closing);
    EditShutdown(); assert(reg.stops == 1 && dr.stops == 0 && touchStops == 1); Stopped();
    ResetFakes(); touchReady = false; assert(!EditWire());
    assert(reg.stops == 1 && dr.stops == 1 && touchStops == 0); Stopped();
    ResetFakes(); reg.ready = dr.ready = co.ready = false; assert(!EditWire());
    assert(reg.stops == 0 && dr.stops == 0 && touchWires == 0); Stopped();
    ResetFakes(); assert(WireEnabled()); EditShutdown(); Stopped();
}
}
int main(int argc, char **argv) {
    // 修正前の個々の失敗を比較できるよう、再現ケースを一つずつ走らせられる。
    if (argc == 2) {
        if (!std::strcmp(argv[1], "partial")) PartialBegin();
        else if (!std::strcmp(argv[1], "stopped")) NoNewAfterStop();
        else if (!std::strcmp(argv[1], "forced")) Forced(Field::Dream);
        else return 2;
    } else {
        Toggle(); Normal(); PartialBegin(); NoNewAfterStop(); Forced(Field::Town); Forced(Field::Birthday); Forced(Field::Dream); Forced(Field::Country); Forced(Field::RegistrationDate);
        RequestedWithoutFrame();
        OwnerChanged(); ClosingAndReturning(); AddedRoutes(); Rollback();
    }
    std::puts("card native connection and shutdown (fakes): ok");
}
