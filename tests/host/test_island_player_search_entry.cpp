#include "game/island_keyboard.hpp"
#include "features/island_sessions/player_search.hpp"
#include "game/island_search.hpp"
#include "game/island_join.hpp"
#include "game/island_identity.hpp"
#include "game/island_test_trip.hpp"
#include "game/island_test_observe.hpp"
#include "game/input_hook.hpp"
#include "game/bottom_screen.hpp"
#include "game/island_session_clock.hpp"
#include "core/input_block.hpp"
#include "ui/native_panels.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <string>

namespace test {
namespace helper=gohan::features::island_sessions::player_search;
namespace browser=gohan::game::island_search;
namespace joiner=gohan::game::island_join;
namespace trip=gohan::game::island_test_trip;
namespace id=gohan::game::island_identity;
namespace panels=gohan::ui::native_panels;
using gohan::game::island_sessions::Session;
using gohan::game::island_sessions::Reception;
constexpr std::uint32_t Own=0x12345678, Target=0xABCDEF12, R1=0xFFFFFFFF, R2=0x80000000;
std::uint32_t now=0;
std::uint16_t buttons=0;
bool pending=false, scanning=false, asked=false;
bool joined_busy=false;
unsigned browse_starts=0, join_starts=0, wrong_id_reads=0, join_cancels=0;
std::uint32_t selected=0;
browser::Status browser_state=browser::Status::Idle;
joiner::Status joiner_state=joiner::Status::Idle;
trip::Phase trip_state=trip::Phase::Home;
std::array<Session,3> rows{};
unsigned rows_count=0;
id::VerifiedSnapshot snapshot{};
gohan::menu::Question question{};
std::string latest;
void Tick(std::uint32_t advance=16) { now+=advance; helper::Step(); }
void Choose(int row) {
    assert(panels::Choices().InUse() && !panels::Choices().closing);
    panels::Choices().Content().decision=row;
    Tick(); assert(panels::Choices().closing);
    Tick(); assert(panels::Choices().closing); // 片付くまでは再表示しない
    panels::Choices().FinishClose();
    Tick();
}
bool leased=false,activeKey=false;
std::uint32_t answerID=0;
void Digits(std::uint32_t value) {
    assert(activeKey && leased);
    answerID=value; Tick(); Tick();
}
void Inputs(bool confirm, bool two=true) {
    assert(helper::Start()); Tick(); assert(scanning);
    Digits(Target); Digits(R1);
    if (two) { Choose(0); Digits(R2); }
    Choose(1); assert(asked && !browse_starts);
    auto cb=question.answer; asked=false; cb(confirm); Tick();
}
}

namespace gohan::game::island_sessions {
std::uint32_t Milliseconds() { return test::now; }
}
namespace gohan::game {
BottomScreenSnapshot ReadBottomScreen() {
    return {.available=true,.field_ready=true,.screen_gone=true};
}
bool InputControllerReady() { return true; }
InputSnapshot ReadInputSnapshot() { InputSnapshot s; s.buttons=test::buttons; return s; }
}
namespace gohan::game::island_keyboard {
bool Active(){return test::activeKey;}
bool Open(){test::activeKey=true;return true;}
Result Poll(std::uint32_t &out,bool cancel){
    if(cancel){test::activeKey=false;return Result::Cancel;}
    if(!test::answerID) return Result::Waiting;
    out=test::answerID; test::answerID=0;test::activeKey=false;return Result::Submit;
}
}
namespace gohan::ui::bottom_screen_lease {
bool AcquireExclusive(std::uint32_t){test::leased=true;return true;}
bool ReleaseExclusive(std::uint32_t){test::leased=false;return true;}
LeaseStatus Status() {
    LeaseStatus s; s.hidden=test::leased; s.restored=!test::leased; if (test::panels::Choices().InUse()) { s.restored=false; s.drained=false; } return s;
}
}
namespace gohan::menu {
bool Ask(const Question &q) { test::question=q; test::asked=true; return true; }
bool Asking(void (*answer)(bool)) { return test::asked && test::question.answer==answer; }
void CancelAskFor(void (*answer)(bool)) { if (Asking(answer)) { test::asked=false; test::question={}; } }
bool PostText(const char *,const char *message,bool) { test::latest=message; return true; }
}
namespace gohan::game::island_search {
bool CanStart(){return !test::pending;}
bool Start(){ ++test::browse_starts; test::browser_state=Status::Searching; return true; }
void Step(){}
void Cancel(){ test::browser_state=Status::Cancelled; }
bool Busy(){return test::browser_state==Status::Searching || test::browser_state==Status::Connecting;}
bool Drained(){return !test::pending && !Busy();}
bool CloseConnection(){return !test::pending;}
Status State(){return test::browser_state;}
std::span<const island_sessions::Session> Results(){return {test::rows.data(),test::rows_count};}
}
namespace gohan::game::island_join {
bool Start(island_sessions::Session s) {
    assert(s.id==test::R1 || s.id==test::R2);
    ++test::join_starts; test::selected=s.id; test::joined_busy=true;
    test::joiner_state=Status::Validating; test::browser_state=island_search::Status::Searching;
    return true;
}
void Step(){
    if(test::joiner_state==Status::Validating) {
        test::joiner_state=Status::Armed;
        test::browser_state=island_search::Status::Cancelled;
    }
}
bool Busy(){return test::joined_busy;}
Status State(){return test::joiner_state;}
void Cancel(){ ++test::join_cancels; test::joined_busy=false; test::joiner_state=Status::Cancelled;
    test::browser_state=island_search::Status::Cancelled; }
}
namespace gohan::game::island_test_trip {
bool Capture(Owner &o){ o.key=test::Own; return true; }
Phase Read(const Owner &){return test::trip_state;}
}
namespace gohan::game::island_identity {
bool ReadVerified(VerifiedSnapshot &v,std::uint32_t expected) {
    assert(expected==test::selected && expected);
    if (test::snapshot.snapshot.session!=expected) { ++test::wrong_id_reads; v={}; return false; }
    v=test::snapshot; return true;
}
}
#ifdef GOHAN_DEV
namespace gohan::game::island_test_observe {
void Clear(){}
void Mark(Event){}
void SetScanning(bool value){test::scanning=value;}
}
#endif
int main() {
    using namespace test;
    // 取消された確認からは、一切の通信を始めない。
    Inputs(false,false); Tick(); assert(!helper::Busy() && !browse_starts);
    Inputs(true);
    Tick(4999); assert(!browse_starts);
    Tick(1); assert(browse_starts==1);
    rows={Session{0x42,1,4,Reception::Open},Session{},Session{}}; rows_count=1;
    browser_state=browser::Status::Ready; pending=true; Tick(); assert(!join_starts);
    Tick(6000); assert(browse_starts==1);
    pending=false; Tick(); Tick(5000); assert(browse_starts==2);
    rows={Session{0x42,1,4,Reception::Open},Session{R2,1,4,Reception::Open},Session{R1,1,4,Reception::Open}}; rows_count=3;
    browser_state=browser::Status::Ready; Tick(); assert(join_starts==1 && selected==R2);
    Tick(); Tick(); assert(helper::ExpectedSession()==R2);
    trip_state=trip::Phase::Travelling; joiner_state=joiner::Status::Started; Tick();
    trip_state=trip::Phase::Island; joined_busy=false; snapshot.snapshot.session=R1; Tick(); assert(wrong_id_reads==1);
    snapshot.snapshot.session=R2; snapshot.own=0; snapshot.registered=snapshot.active=3; snapshot.ready=1;
    snapshot.snapshot.players[0].id=Own; snapshot.snapshot.players[1].id=Target;
    Tick(3001); assert(helper::Busy()); // 未受信枠を一致にしない
    snapshot.snapshot.players[1].id=0x11112222; snapshot.ready=3; Tick(); Tick(3000);
    assert(latest.find("帰って")!=std::string::npos);
    Tick(6000); assert(browse_starts==2); // 実帰還を待つ
    trip_state=trip::Phase::Home; Tick(); Tick(5000); assert(browse_starts==3);
    browser_state=browser::Status::Ready; Tick(); assert(join_starts==2 && selected==R1);
    Tick(); Tick(); trip_state=trip::Phase::Travelling; joiner_state=joiner::Status::Started; Tick();
    trip_state=trip::Phase::Island; joined_busy=false; snapshot.snapshot.session=R1;
    snapshot.snapshot.players[1].id=Target; Tick(); assert(latest.find("一致しました")!=std::string::npos);
    Tick(); assert(!helper::Busy() && !scanning);
    // 再検索の新しい入力・B中止は前回IDを流用しない。
    trip_state=trip::Phase::Home; browse_starts=join_starts=0;
    Inputs(true,false); Tick(5000); assert(browse_starts==1);
    buttons=gohan::core::input_block::part::B; Tick(); buttons=0; Tick();
    assert(!helper::Busy() && !join_starts);
    // 別機能の確認へすり替わった場合、自分の確認の所有だけを失い、新しい確認を消さない。
    assert(helper::Start()); Tick(); Digits(Target); Digits(R1); Choose(1);
    assert(asked); question={ "別の確認", "はい", +[](bool){} };
    Tick(); Tick(); assert(!helper::Busy() && asked); asked=false; question={};

    // 入室後のBは次の試行を止めるだけ。純正帰還前には検索を再開しない。
    browse_starts=join_starts=0; Inputs(true,false); Tick(5000);
    rows={Session{R1,1,4,Reception::Open},Session{},Session{}}; rows_count=1;
    browser_state=browser::Status::Ready; Tick(); Tick(); Tick();
    trip_state=trip::Phase::Travelling; joiner_state=joiner::Status::Started; Tick();
    trip_state=trip::Phase::Island; joined_busy=false;
    buttons=gohan::core::input_block::part::B; Tick(); buttons=0; Tick(6000);
    assert(helper::Busy() && browse_starts==1);
    trip_state=trip::Phase::Home; Tick(); Tick(6000);
    assert(!helper::Busy() && browse_starts==1);
    std::puts("island player search entry: input, consent ownership, exact room, native drain, return, match, B cancel OK");
}

namespace gohan::game::island_join { bool DepartNow() { return true; } }
