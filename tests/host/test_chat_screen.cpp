// 時刻の窓を開く手順（NativeScreen）と、その間の下画面の貸し出しの動き。
#include "ui/native_screen.hpp"
#include "ui/lease/lease_machine.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan;
using ui::LeaseCommand;
using ui::LeaseStage;

namespace {
std::uint32_t owners = 0;
bool busy_mailbox = false;
unsigned requests = 0;
bool accept = true, idle = false;
bool Acquire(std::uint32_t o, bool) { if (busy_mailbox) return false; owners |= o; return true; }
bool Release(std::uint32_t o) { if (busy_mailbox) return false; owners &= ~o; return true; }
bool Returned(std::uint32_t) { return !busy_mailbox; }
bool Request() { ++requests; return accept; }
bool Idle() { return idle; }
const ui::PanelLease lease{Acquire, Release, Returned};
const ui::NativeScreen::Native native{Request, Idle};
ui::LeaseStatus Hidden(bool hidden) { ui::LeaseStatus s; s.hidden = hidden; return s; }
void Reset() { owners = 0; busy_mailbox = false; requests = 0; accept = true; idle = false; }
} // namespace

static void TestScreen() {
    using Event = ui::NativeScreen::Event;
    Reset();
    ui::NativeScreen s(16, lease);
    assert(s.Begin(native, 5) && owners == 16 && s.Busy());
    assert(!s.Begin(native, 5)); // 使用中
    // 地図が隠れるまで要求しない。
    assert(s.Step(Hidden(false), 5, true) == Event::None && requests == 0);
    assert(s.Step(Hidden(true), 5, true) == Event::None && requests == 1);
    // 受理した要求は出し直さない。閉じ終わるまで持ち主のまま。
    assert(s.Step(Hidden(true), 5, true) == Event::None && requests == 1 && owners == 16);
    // 要求の後は条件（項目の OFF など）が外れても見届ける。
    assert(s.Step(Hidden(false), 5, false) == Event::None);
    idle = true;
    assert(s.Step(Hidden(false), 5, false) == Event::Finished && owners == 0 && !s.Busy());

    // 条件が外れた・要求が通らない・上限を超えた → 失敗で持ち主を返す。
    Reset();
    assert(s.Begin(native, 5));
    assert(s.Step(Hidden(false), 5, false) == Event::Failed && owners == 0);
    assert(s.Begin(native, 5)); accept = false;
    assert(s.Step(Hidden(true), 5, true) == Event::Failed && owners == 0 && requests == 1);
    Reset(); assert(s.Begin(native, 5));
    for (unsigned i = 0; i < ui::NativeScreen::WaitLimit; ++i) assert(s.Step(Hidden(false), 5, true) == Event::None);
    assert(s.Step(Hidden(false), 5, true) == Event::Failed && owners == 0);
    // 部屋が変われば黙ってやめる（要求の後でも）。
    Reset(); assert(s.Begin(native, 5));
    s.Step(Hidden(true), 5, true);
    assert(s.Step(Hidden(true), 6, true) == Event::Abandoned && owners == 0);
    // 返せなかった時は次のフレームで返し直す。返し終わるまで次を始めない。
    Reset(); assert(s.Begin(native, 5));
    busy_mailbox = true;
    assert(s.Step(Hidden(false), 7, true) == Event::Abandoned && s.Busy() && owners == 16);
    assert(!s.Begin(native, 7));
    busy_mailbox = false;
    assert(s.Step(Hidden(false), 7, true) == Event::None && owners == 0 && !s.Busy());
    // 貸し出しを頼めなければ始めない。
    busy_mailbox = true; assert(!s.Begin(native, 7)); busy_mailbox = false;
}

static ui::LeaseProbe Field() {
    ui::LeaseProbe p; p.room = 1; p.owners = 16; p.tab_settled = true;
    p.commands_consumed = p.tab_command_consumed = true;
    p.field_ready = true; p.map_present = true; p.resources_returned = true; return p;
}
// 時刻の窓の間の貸し出し: 隠す → 窓が開いて閉じる（タブも地図も出ない）→ 持ち主を返す → 戻す。
static void TestLeaseAroundMenu() {
    ui::LeaseMachine m;
    auto p = Field();
    assert(m.Step(p) == LeaseCommand::HideMap);
    p.map_present = false; p.hide_done = true; p.field_ready = false;
    m.Step(p); m.Step(p); assert(m.Hidden());
    // 窓が出ている間（メニューが開く・閉じる）も Hidden のまま。閉じる命令は出さない。
    p.menu_open = true; p.tab_settled = false;
    for (int i = 0; i < 10; ++i) assert(m.Step(p) == LeaseCommand::None && m.Stage() == LeaseStage::Hidden);
    // メニューが空になったら持ち主を返す。タブが落ち着いたら戻す。
    p.menu_open = false; p.owners = 0;
    assert(m.Step(p) == LeaseCommand::None);
    p.tab_settled = true;
    assert(m.Step(p) == LeaseCommand::Restore);
    // 返した後にゲームが自分で地図同期タブ入場をした時は、止めた切り替えをやり直すだけ（隠し直さない）。
    ui::LeaseMachine g; p = Field();
    g.Step(p); p.map_present = false; p.hide_done = true; p.field_ready = false; g.Step(p); g.Step(p);
    assert(g.Hidden());
    p.owners = 0; p.parked = true; p.parked_ready = true;
    assert(g.Step(p) == LeaseCommand::Resume && g.Restoring() && !g.Holding());
}

// クローゼットからチャットへ戻る: 隠したまま持ち主を返して手渡す（地図とタブを戻さない）。
static void TestHandOver() {
    ui::LeaseMachine m;
    auto p = Field();
    m.Step(p); p.map_present = false; p.hide_done = true; p.field_ready = false; m.Step(p); m.Step(p);
    assert(m.Hidden() && m.Holding());
    // ゲームの画面（チャット）がタブを出さずに開いている。持ち主を返すのと同じフレームで手渡す。
    p.owners = 0; p.menu_open = true; p.tab_settled = true;
    m.HandOver();
    assert(m.Step(p) == LeaseCommand::None && m.Stage() == LeaseStage::Shown && m.Restored() && !m.Holding());
    assert(m.Drained());
    // その後、チャットが普通に終わってゲームが地図同期タブ入場をしても止めない・戻す命令も出さない。
    p.menu_open = false; p.field_ready = false; p.tab_settled = false;
    for (int i = 0; i < 5; ++i) assert(m.Step(p) == LeaseCommand::None && !m.Holding());
    p.map_present = true; p.field_ready = true; p.tab_settled = true;
    assert(m.Step(p) == LeaseCommand::None && m.Stage() == LeaseStage::Shown);
    // ほかの持ち主が残っていれば手渡さない（従来どおり隠したまま）。
    ui::LeaseMachine k; p = Field();
    k.Step(p); p.map_present = false; p.hide_done = true; p.field_ready = false; k.Step(p); k.Step(p);
    k.HandOver();
    assert(k.Step(p) == LeaseCommand::None && k.Stage() == LeaseStage::Hidden);
    // 手渡しの印は一度きり。後で持ち主が全部いなくなれば従来どおり戻す。
    p.owners = 0;
    assert(k.Step(p) == LeaseCommand::Restore);
    // Hidden でない時の手渡しは何もしない。
    ui::LeaseMachine s; p = Field(); p.owners = 0;
    s.HandOver();
    assert(s.Step(p) == LeaseCommand::None && s.Stage() == LeaseStage::Shown);
}

int main() {
    TestScreen();
    TestLeaseAroundMenu();
    TestHandOver();
    std::puts("test_chat_screen: OK");
}
