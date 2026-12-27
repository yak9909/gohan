#include "game/card_edit.hpp"
#include "game/card_register.hpp"
#include "game/card_dream.hpp"
#include "game/card_touch.hpp"
#include "game/player.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::card;
namespace {
constexpr std::uintptr_t owner = 0x12345678;
Field selected = Field::None, opened = Field::None;
bool hidden = false, returning = false, healthy = true, offline = true, regReady = true, dreamReady = true;
bool regBusy = false, dreamBusy = false, finish = false;
unsigned availMask = 0, regCalls = 0, dreamCalls = 0, aborts = 0;
}
namespace gohan::game::clock { bool Offline() { return offline; } }
namespace gohan::game::player {
    generated::AcnlPlayerSave *LocalSave() { return reinterpret_cast<generated::AcnlPlayerSave *>(owner); }
}
namespace gohan::game::card::registration {
bool Wire() { return regReady; }
void Shutdown() {}
bool Supports(Field field) { return regReady && field != Field::Dream && field != Field::None; }
bool Busy() { return regBusy; }
bool Begin(Field field, std::uintptr_t person) {
    assert(hidden && person == owner && !dreamBusy);
    opened = field; ++regCalls; regBusy = true; finish = false; return true;
}
PollResult Step() { if (!finish) return PollResult::Pending; regBusy = false; return PollResult::Finished; }
void Abort() { ++aborts; regBusy = false; }
}
namespace gohan::game::card::dream {
bool Wire() { return dreamReady; }
void Shutdown() {}
bool CanBegin(std::uintptr_t person) { return dreamReady && person == owner; }
bool Busy() { return dreamBusy; }
bool Begin(std::uintptr_t person) {
    assert(hidden && person == owner && !regBusy);
    opened = Field::Dream; ++dreamCalls; dreamBusy = true; finish = false; return true;
}
PollResult Step() { if (!finish) return PollResult::Pending; dreamBusy = false; return PollResult::Finished; }
void Abort() { ++aborts; dreamBusy = false; }
}
namespace gohan::game::card::touch {
bool Wire() { return true; }
void Shutdown() {}
void SetAvailable(unsigned mask) { availMask = mask; }
Field TakeSelection(std::uintptr_t &person) { person = owner; const auto value = selected; selected = Field::None; return value; }
bool BeginClose() { hidden = true; return true; }
bool Closed() { return hidden; }
bool Healthy() { return healthy; }
bool Busy() { return hidden || returning; }
bool BeginReturn() { assert(hidden && !regBusy && !dreamBusy); returning = true; return true; }
bool Returned() { assert(returning); hidden = false; returning = false; return true; }
void Abort() { selected = Field::None; hidden = false; returning = false; }
}
int main() {
    assert(EditWire() && availMask == 30);
    for (auto field : {Field::Town, Field::Player, Field::Birthday, Field::Dream}) {
        selected = field; opened = Field::None;
        EditStep(false); assert(hidden && opened == Field::None);
        EditStep(false); assert(opened == field);
        EditStep(false); assert(!returning);
        finish = true; EditStep(false); assert(hidden);
        EditStep(false); assert(returning);
        EditStep(false); assert(!hidden);
    }
    assert(regCalls == 3 && dreamCalls == 1);
    selected = Field::Dream; EditStep(true); assert(!hidden);
    selected = Field::Dream; EditStep(false); EditStep(false); assert(dreamBusy);
    offline = false; EditStep(false); assert(!dreamBusy && aborts == 1 && !hidden);
    offline = true; assert(EditStop()); EditShutdown();
    dreamReady = false; assert(EditWire() && availMask == 14);
    selected = Field::Dream; EditStep(false); assert(!hidden);
    EditShutdown();
    std::puts("card native connection (fakes): ok");
}
