#include "game/card_edit.hpp"
#include "game/card_shutdown.hpp"
#include "game/card_register.hpp"
#include "game/card_dream.hpp"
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
        if (!aborted && !stopped) ++commits;
        busy = false;
        return true;
    }
};
Route reg, dr;
void ResetFakes() {
    assert(!reg.installed && !dr.installed && !touchInstalled);
    reg = {}; dr = {}; selected = opened = Field::None;
    hidden = closing = returning = false; healthy = offline = true;
    closeReady = returnReady = touchReady = touchDrain = true;
    availMask = touchWires = touchStops = touchAborts = touchRequests = touches = 0;
    currentOwner = owner;
}
void Start(Field field, bool closed = true) {
    selected = field; opened = Field::None;
    closeReady = closed;
    EditStep(false);
    assert(closing && opened == Field::None);
    if (closed) EditStep(false);
}
void Stopped() {
    assert(!reg.installed && !dr.installed && !touchInstalled);
    assert(!reg.busy && !dr.busy && !hidden && !closing && !returning);
    const auto before = reg.begins + dr.begins;
    const auto beforeTouch = touches;
    selected = Field::Dream;
    EditStep(false);
    assert(reg.begins + dr.begins == before && touches == beforeTouch);
    const auto count = reg.stops + dr.stops + touchStops;
    EditShutdown(); // 冪等
    assert(reg.stops + dr.stops + touchStops == count);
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
bool Supports(Field field) { return reg.installed && field != Field::Dream && field != Field::None; }
bool Busy() { return reg.busy; }
bool Begin(Field field, std::uintptr_t person) { assert(hidden && person == owner && !dr.busy); return reg.Begin(field); }
PollResult Step() { return reg.Step() ? PollResult::Finished : PollResult::Pending; }
void Abort() { reg.Abort(); }
}
namespace gohan::game::card::dream {
bool Wire() { return dr.Wire(); }
void RequestShutdown() { dr.Request(); }
void Shutdown() { dr.Shutdown(); }
bool CanBegin(std::uintptr_t person) { return dr.installed && person == owner; }
bool Busy() { return dr.busy; }
bool Begin(std::uintptr_t person) { assert(hidden && person == owner && !reg.busy); return dr.Begin(Field::Dream); }
PollResult Step() { return dr.Step() ? PollResult::Finished : PollResult::Pending; }
void Abort() { dr.Abort(); }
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
bool BeginReturn() { assert(hidden && !reg.busy && !dr.busy); returning = true; return true; }
bool Returned() { assert(returning); if (!returnReady) return false; hidden = false; returning = false; return true; }
void Abort() {
    ++touchAborts; selected = Field::None;
    if (touchDrain) hidden = closing = returning = false;
}
}
namespace {
void Normal() {
    ResetFakes(); assert(EditWire() && availMask == 30);
    for (auto field : {Field::Town, Field::Player, Field::Birthday, Field::Dream}) {
        Start(field); assert(opened == field);
        EditStep(false); assert(!returning);
        reg.finish = dr.finish = true;
        EditStep(false); assert(hidden);
        EditStep(false); assert(returning);
        EditStep(false); assert(!hidden);
    }
    assert(reg.begins == 3 && dr.begins == 1 && reg.commits == 3 && dr.commits == 1);
    selected = Field::Dream; EditStep(true); assert(!hidden);
    Start(Field::Dream); assert(dr.busy);
    offline = false; EditStep(false); assert(!dr.busy && dr.aborts == 1 && !hidden);
    offline = true; assert(EditStop()); EditShutdown(); Stopped();
}
void PartialBegin() {
    ResetFakes(); assert(EditWire());
    reg.beginOk = false; reg.partial = true; reg.drain = false;
    Start(Field::Town); assert(reg.busy && reg.begins == 1);
    reg.finish = true;
    // EditorはInputにならなかったが、実ルートは生成途中で所有している。
    EditStop();
    assert(reg.aborts != 0 && reg.commits == 0 && !reg.busy);
    EditShutdown(); Stopped();
}
void NoNewAfterStop() {
    ResetFakes(); assert(EditWire());
    assert(EditStop());
    const auto before = touches;
    selected = Field::Dream; EditStep(false); EditStep(false);
    assert(!hidden && !closing && !dr.busy && dr.begins == 0 && touches == before);
    EditShutdown(); Stopped();
}
void Forced(Field field) {
    ResetFakes(); assert(EditWire());
    Start(field); assert(reg.busy || dr.busy);
    reg.drain = dr.drain = touchDrain = false;
    assert(!EditStop()); assert(reg.busy || dr.busy);
    EditShutdown(); // ここからゲームのフレームが進まない。
    assert(reg.forced + dr.forced == 1 && reg.commits + dr.commits == 0);
    Stopped();
}
void RequestedWithoutFrame() {
    ResetFakes(); assert(EditWire()); Start(Field::Birthday);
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
    ResetFakes(); assert(EditWire()); Start(Field::Dream);
    dr.drain = false; currentOwner = owner + 4;
    EditStep(false); assert(dr.aborts != 0 && dr.busy && dr.commits == 0);
    dr.finish = true; EditStop(); assert(dr.commits == 0);
    EditShutdown(); Stopped();
}
void ClosingAndReturning() {
    ResetFakes(); assert(EditWire()); Start(Field::Player, false); assert(!reg.busy);
    touchDrain = false; assert(!EditStop()); EditShutdown(); Stopped();
    ResetFakes(); assert(EditWire()); Start(Field::Birthday); reg.finish = true;
    EditStep(false); EditStep(false); assert(returning && !reg.busy);
    returnReady = false; touchDrain = false; assert(!EditStop()); EditShutdown(); Stopped();
}
void Rollback() {
    ResetFakes(); dr.ready = false; assert(EditWire() && availMask == 14);
    selected = Field::Dream; EditStep(false); assert(!hidden && !closing);
    EditShutdown(); assert(reg.stops == 1 && dr.stops == 0 && touchStops == 1); Stopped();
    ResetFakes(); touchReady = false; assert(!EditWire());
    assert(reg.stops == 1 && dr.stops == 1 && touchStops == 0); Stopped();
    ResetFakes(); reg.ready = dr.ready = false; assert(!EditWire());
    assert(reg.stops == 0 && dr.stops == 0 && touchWires == 0); Stopped();
    ResetFakes(); assert(EditWire()); EditShutdown(); Stopped();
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
        Normal(); PartialBegin(); NoNewAfterStop(); Forced(Field::Town); Forced(Field::Birthday); Forced(Field::Dream);
        RequestedWithoutFrame();
        OwnerChanged(); ClosingAndReturning(); Rollback();
    }
    std::puts("card native connection and shutdown (fakes): ok");
}
