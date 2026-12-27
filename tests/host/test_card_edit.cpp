#include "game/card_edit.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::card;
namespace {
Field selection;
std::uintptr_t owner = 7;
bool available = true, open_ok = true, same = true, close_ok = true;
EditPoll closed = EditPoll::Pending, polled = EditPoll::Pending, opened = EditPoll::Pending, returned = EditPoll::Pending;
unsigned close_count = 0, input_count = 0, abort_input = 0, abort_card = 0;
Field selected_input;
Field Selection(std::uintptr_t &o) { o = owner; const auto s = selection; selection = Field::None; return s; }
bool Available(Field, std::uintptr_t) { return available; }
bool Same(std::uintptr_t o) { return same && o == owner; }
bool Close() { ++close_count; return close_ok; }
EditPoll Closed() { return closed; }
bool Input(Field s, std::uintptr_t o) { assert(o == owner); ++input_count; selected_input = s; return open_ok; }
EditPoll Poll(Field s) { assert(s == selected_input); return polled; }
EditPoll Opened() { return opened; }
EditPoll Returned() { return returned; }
void AbortInput(Field) { ++abort_input; }
void AbortCard() { ++abort_card; }
const EditBackend backend{Selection, Available, Same, Close, Closed, Input, Poll, Opened, Returned, AbortInput, AbortCard};
void Finish(Editor &e) {
    opened = EditPoll::Finished; returned = EditPoll::Finished;
    e.Step(backend); assert(e.State() == EditState::Returning);
    e.Step(backend); assert(e.State() == EditState::Idle);
}
}
int main() {
    Editor e;
    for (const auto field : {Field::Town, Field::Player, Field::Birthday, Field::Dream, Field::Country, Field::RegistrationDate}) {
        selection = field; closed = EditPoll::Pending; polled = EditPoll::Pending;
        e.Step(backend); assert(e.State() == EditState::Closing);
        const unsigned before = input_count;
        e.Step(backend); assert(input_count == before);
        closed = EditPoll::Finished; e.Step(backend);
        assert(e.State() == EditState::Input && input_count == before + 1 && selected_input == field);
        e.Step(backend); assert(e.State() == EditState::Input);
        polled = EditPoll::Finished; e.Step(backend); assert(e.State() == EditState::Reopening);
        Finish(e);
    }
    auto n = close_count;
    selection = Field::Town; available = false; e.Step(backend); assert(close_count == n && abort_card == 1);
    available = true; selection = Field::Dream; open_ok = false;
    e.Step(backend); e.Step(backend); assert(e.State() == EditState::Reopening); Finish(e);
    open_ok = true; selection = Field::Player; e.Step(backend); e.Step(backend);
    same = false; e.Step(backend); assert(e.State() == EditState::Idle && abort_input == 1 && abort_card == 2);
    same = true; selection = Field::Birthday; e.Step(backend); e.Step(backend);
    polled = EditPoll::Failed; e.Step(backend); assert(abort_input == 2 && e.State() == EditState::Reopening); Finish(e);
    std::puts("card edit integration: ok");
}
