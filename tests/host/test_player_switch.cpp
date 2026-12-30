// プレイヤーの切り替えの進め方。
#include "game/player_switch_rules.hpp"
#include "game/reaction_exit.hpp"
#include "features/player_switch/pick_flow.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gohan::game;
using namespace gohan::game::player_switch;
namespace {
struct World {
    switch_watch::Sample s{};
    bool saving = false, changed = false, ready = true, ended = false, accepts = true;
    std::uint32_t loader = 2;
    unsigned current = 0;
    std::string calls;
    World() {
        s[switch_watch::NextRoom] = 0xA5;
        s[switch_watch::Requested] = 0xFFFF;
        s[switch_watch::Scene] = 0x33000000;
        s[switch_watch::Making] = 1;
        s[switch_watch::Actor] = 0x33010000;
        s[switch_watch::FriendFile] = 0x31FD3510;
        s[switch_watch::FriendFile + 1] = 1;
        s[switch_watch::Count] = 8;
    }
    void Ask() { s[switch_watch::Requested] = 1; s[switch_watch::NextRoom] = 0; }
    void Clear() { s[switch_watch::Scene] = s[switch_watch::Making] = s[switch_watch::Actor] = 0; }
};
struct Game {
    World *w = nullptr;
    bool Read(switch_watch::Sample &out) { out = w->s; return true; }
    bool Saving() { return w->saving; }
    std::uint32_t Loader() { return w->loader; }
    bool LoadEnded() { return w->ended; }
    bool FriendsReady() { return w->ready; }
    bool FriendsChanged() { return w->changed; }
    unsigned Current() { return w->current; }
    bool Exists(unsigned n) { return n < 3; }
    bool Move(unsigned n) { if (w->accepts) w->calls += "M" + std::to_string(n); return w->accepts; }
    void Swap(unsigned n) { w->calls += "S" + std::to_string(n); w->current = n; w->ready = false; w->loader = 0; w->s[switch_watch::FriendFile + 1] = 0; }
    void StartLoad() { w->calls += "L"; w->loader = 1; }
    void FinishLoad() { w->calls += "F"; w->ready = true; }
};
void Success(std::uint32_t result) {
    World w;
    Machine<Game> m{Game{&w}};
    assert(m.Request(1) == Reason::None && w.calls == "M1" && m.At() == Stage::Waiting);
    assert(m.Request(2) == Reason::Moving); // 途中では受けない
    w.Ask();
    for (int i = 0; i < 20; ++i) assert(m.Step() == Event::None);
    assert(w.calls == "M1"); // 古い部屋がある間は替えない
    w.Clear();
    for (int i = 0; i < 3; ++i) assert(m.Step() == Event::None);
    assert(w.calls == "M1S1L"); // 間の時が続いても 1 回だけ
    w.ended = true;
    w.loader = result;
    assert(m.Step() == Event::None && m.Step() == Event::Done && w.calls == "M1S1LF" && w.current == 1 && m.At() == Stage::Idle);
}
template <class Change> Reason Refused(Change change, unsigned n = 1) {
    World w;
    change(w);
    Machine<Game> m{Game{&w}};
    const auto why = m.Request(n);
    assert(w.calls.empty() && m.At() == Stage::Idle);
    return why;
}
template <class Change> Reason Cancelled(Change change) {
    World w;
    Machine<Game> m{Game{&w}};
    assert(m.Request(1) == Reason::None);
    w.Ask();
    w.Clear();
    change(w);
    assert(m.Step() == Event::Cancelled && w.calls == "M1" && w.current == 0 && m.At() == Stage::Idle);
    return m.Why();
}
} // namespace
void NativeBook() {
    using namespace reaction_exit;
    using namespace detail;
    Observation s;
    assert(Decide(s) == Action::Reject);
    s.readable = true;
    assert(Decide(s) == Action::Clear);
    s.managerBook = 0x1000;
    assert(Decide(s) == Action::Wait);
    s.liveBook = 0x1000;
    assert(Decide(s) == Action::Reject);
    s.stock = s.normal = true;
    assert(Decide(s) == Action::Wait);
    s.ready = s.waiting = true;
    assert(Decide(s) == Action::CloseBook);
    s.closing = true;
    assert(Decide(s) == Action::Wait);
    s.managerBook = 0;
    assert(Decide(s) == Action::Wait); // 退場アニメ終了だけでは、破棄の本人ページ印はまだ
    s.liveBook = 0;
    assert(Decide(s) == Action::Clear);
    s.managerBook = 0x1000; s.liveBook = 0x2000;
    assert(Decide(s) == Action::Reject);
    s.liveBook = s.managerBook; s.closing = false; s.normal = false;
    assert(Decide(s) == Action::Reject); // 本人ではない特別な帳
    s.normal = true;
    const Identity who{0x3000, 0x4000, 0, 5, 6};
    Session session;
    assert(session.Track(who, s) && session.Same(who));
    auto other = who; ++other.scene;
    assert(!session.Track(other, s));
    other = who; ++other.player;
    assert(!session.Track(other, s));
    other = who; ++other.town;
    assert(!session.Track(other, s));
    other = who; ++other.save;
    assert(!session.Track(other, s));
    other = who; ++other.slot;
    assert(!session.Track(other, s));
    s.managerBook = s.liveBook = 0x2000;
    assert(!session.Track(who, s));
    s.managerBook = 0; s.liveBook = 0x1000;
    assert(session.Track(who, s)); // 同じ帳の退場中
    s.liveBook = 0;
    assert(session.Track(who, s));
    s.managerBook = s.liveBook = 0x1000;
    assert(!session.Track(who, s)); // 同じ番地を再利用して開いても対象外
    Session empty;
    s.managerBook = s.liveBook = 0;
    assert(empty.Track(who, s));
    s.managerBook = s.liveBook = 0x1000;
    assert(!empty.Track(who, s));
}
void PickModel() {
    using namespace gohan::features::player_switch;
    using reaction_exit::State;
    PickFlow p;
    p.Begin();
    assert(p.Prepare(State::Waiting, true, false) == PickAction::Wait);
    assert(p.Prepare(State::Clear, true, false) == PickAction::Wait);
    assert(p.Prepare(State::Clear, true, true) == PickAction::Show);
    p.Shown(1);
    assert(p.Choose(1, true, false) == PickAction::Wait);
    p.Selected(2);
    assert(p.Returned(1, false, true) == PickAction::Wait);
    assert(p.Returned(1, true, false) == PickAction::Wait);
    assert(p.Returned(1, true, true) == PickAction::Request && p.Resident() == 2);
    p.Reset();
    assert(p.Returned(1, true, true) == PickAction::Wait);
    p.Begin();
    assert(p.Prepare(State::Unsupported, true, true) == PickAction::Reject);
    assert(p.Prepare(State::Waiting, false, true) == PickAction::Changed);
    for (unsigned i = 1; i < PickFlow::Limit; ++i) assert(p.Prepare(State::Waiting, true, false) == PickAction::Wait);
    assert(p.Prepare(State::Waiting, true, false) == PickAction::Timeout);
    p.Shown(8);
    assert(p.Choose(9, true, false) == PickAction::Changed);
    assert(p.Choose(8, false, false) == PickAction::Reject);
    for (unsigned i = 1; i < PickFlow::Limit; ++i) assert(p.Choose(8, true, true) == PickAction::Wait);
    assert(p.Choose(8, true, true) == PickAction::Timeout);
    p.Selected(3);
    assert(p.Returned(9, true, true) == PickAction::Changed);
    for (unsigned i = 1; i < PickFlow::Limit; ++i) assert(p.Returned(8, false, false) == PickAction::Wait);
    assert(p.Returned(8, false, false) == PickAction::Timeout);
}
int main() {
    NativeBook(); PickModel();
    using namespace switch_watch;
    assert(Fields[FriendFile].address == 0x97C030 && Fields[FriendFile + 1].address == 0x97C02C && Fields[MailFile].address == 0x97C058 &&
           Fields[DesignFile].address == 0x97C080 && Fields[ExhibitionFile].address == 0x97C008);
    Success(2);
    Success(8); // まだファイルの無い人
    assert(Refused([](World &) {}, 0) == Reason::Same && Refused([](World &) {}, 3) == Reason::Missing && Refused([](World &) {}, 9) == Reason::Missing);
    assert(Refused([](World &w) { w.s[Room] = 3; }) == Reason::Room);
    assert(Refused([](World &w) { w.Ask(); }) == Reason::Moving);
    for (unsigned i = 0; i < 3; ++i) {
        assert(Refused([i](World &w) { w.s[Count + i] = 1; }) == Reason::Online);
        assert(Refused([i](World &w) { w.s[FirstBackup + i] = 1; }) == Reason::Backup);
        assert(Cancelled([i](World &w) { w.s[FirstBackup + i] = 1; }) == Reason::Backup); // 直前にも見る
    }
    for (const unsigned i : {12u, 13u, 16u, 17u, 18u, 19u}) assert(Refused([i](World &w) { w.s[i] = 1; }) == Reason::Files);
    for (const unsigned i : {14u, 15u}) assert(Refused([i](World &w) { w.s[i] = 0; }) == Reason::Friends);
    assert(Refused([](World &w) { w.loader = 1; }) == Reason::Friends && Refused([](World &w) { w.changed = true; }) == Reason::FriendsChanged);
    assert(Refused([](World &w) { w.saving = true; }) == Reason::Saving && Refused([](World &w) { w.accepts = false; }) == Reason::Refused);
    assert(Cancelled([](World &w) { w.changed = true; }) == Reason::FriendsChanged && Cancelled([](World &w) { w.saving = true; }) == Reason::Saving);
    assert(Cancelled([](World &w) { w.s[Requested] = 0xFFFF; }) == Reason::Late); // 新しい部屋が作られ始めた
    { // いつまでも片付かない
        World w;
        Machine<Game> m{Game{&w}};
        assert(m.Request(1) == Reason::None);
        w.Ask();
        for (unsigned i = 0; i < TimeLimit; ++i) assert(m.Step() == Event::None);
        assert(m.Step() == Event::Cancelled && w.current == 0);
    }
    { // 読み込みの失敗
        World w;
        Machine<Game> m{Game{&w}};
        assert(m.Request(1) == Reason::None);
        w.Ask();
        w.Clear();
        m.Step();
        m.Step();
        w.ended = true;
        w.loader = 12;
        assert(m.Step() == Event::LoadFailed && m.Why() == Reason::Load && w.calls == "M1S1L");
    }
    std::puts("player_switch OK");
}
