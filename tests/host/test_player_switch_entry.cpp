#include "features/player_switch/player_switch.hpp"
#include "core/frame.hpp"
#include "game/player_switch.hpp"
#include "game/reaction_exit.hpp"
#include "game/bottom_screen.hpp"
#include "menu/notice.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panels.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gohan;
namespace panels = ui::native_panels;
namespace feature = features::player_switch;
namespace native = game::reaction_exit;
namespace swap = game::player_switch;
namespace {
ui::LeaseStatus lease;
game::BottomScreenSnapshot screen;
native::State book = native::State::Clear;
bool same = true;
unsigned current = 0, requests = 0, requested = 0, closeCalls = 0;
swap::Reason result = swap::Reason::None;
std::string message;
void Frame() { core::frame::Dispatch(); }
menu::Result Pick() { return feature::Bindings().front().trigger.run(); }
void Ready(bool ready) { screen.field_ready = screen.tabs_present = ready; screen.menu_open = !ready; }
void Decide(int row) { panels::Choices().Content().decision = row; Frame(); }
void Drain() { panels::Choices().Drain(); Frame(); }
}
namespace gohan::menu {
bool PostText(const char *, const char *text, bool) { message = text; return true; }
}
namespace gohan::ui::bottom_screen_lease {
LeaseStatus Status() { return lease; }
}
namespace gohan::game {
BottomScreenSnapshot ReadBottomScreen() { return screen; }
}
namespace gohan::game::reaction_exit {
State Close(Session &) { ++closeCalls; return book; }
bool SameOwner(const Session &) { return same; }
}
namespace gohan::game::player_switch {
bool Wire() { return true; }
Resident Read(unsigned i) { return i < 2 ? Resident{true, i == current, i ? "B" : "A"} : Resident{}; }
Reason Request(unsigned i) { ++requests; requested = i; return result; }
Event Step() { return Event::None; }
Reason Why() { return Reason::None; }
Stage At() { return Stage::Idle; }
}

int main() {
    auto &panel = panels::Choices();
    auto &f = feature::Feature();
    assert(f.Wire()); Frame();
    // 同じ純正退場経路を使うので拡張のON/OFFを特別扱いしない。
    for (int pass = 0; pass < 2; ++pass) {
        const auto shows = panel.shows, calls = closeCalls, moved = requests;
        book = native::State::Waiting; Ready(false);
        assert(Pick() == menu::Result::Ok && panel.shows == shows && closeCalls == calls);
        for (int frame = 0; frame < 4; ++frame) Frame();
        assert(panel.shows == shows && closeCalls == calls + 4);
        book = native::State::Clear; Frame();
        assert(panel.shows == shows); // 最終破棄後も地図・タブが戻る前は貸し出さない
        Ready(true); Frame();
        assert(panel.used && panel.shows == shows + 1 && panel.cancel == 2);
        Decide(1);
        assert(panel.leaving && requests == moved);
        lease.restored = lease.drained = false;
        Drain();
        assert(requests == moved);
        lease.restored = lease.drained = true; Ready(false); Frame();
        assert(requests == moved);
        Ready(true); Frame(); Frame();
        assert(requests == moved + 1 && requested == 1);
    }
    const auto moved = requests;
    // 帳を公開する前の一瞬を含め、別の画面が閉じていないなら貸し出さない。
    book = native::State::Clear; Ready(false);
    assert(Pick() == menu::Result::Ok); Frame(); assert(!panel.used);
    Ready(true); Frame(); Decide(2); Drain(); assert(requests == moved);
    // 別の画面を開く前に取り消す。
    book = native::State::Waiting; Ready(false);
    assert(Pick() == menu::Result::Ok); Frame();
    assert(Pick() == menu::Result::Ok); book = native::State::Clear; Ready(true); Frame();
    assert(!panel.used && requests == moved);
    // 一覧の決定前のB/やめるで返却する。
    assert(Pick() == menu::Result::Ok); Frame(); Decide(2);
    assert(panel.leaving); Drain(); assert(requests == moved);
    // 本人が替わった。
    assert(Pick() == menu::Result::Ok); Frame(); Decide(1);
    same = false; Drain(); same = true;
    assert(requests == moved);
    // 他機能の新しい窓を閉じない。
    assert(Pick() == menu::Result::Ok); Frame(); Decide(1);
    panel.Drain(); assert(panel.Show({u"other"}, 0));
    const auto closes = panel.closes; Frame();
    assert(panel.used && panel.closes == closes && requests == moved);
    panel.Drain();
    // 純正退場失敗/待ち上限。借りない。
    book = native::State::Waiting;
    assert(Pick() == menu::Result::Ok);
    for (unsigned i = 0; i < 300; ++i) Frame();
    assert(!panel.used && requests == moved && !message.empty());
    book = native::State::Unsupported;
    assert(Pick() == menu::Result::Ok); Frame(); assert(!panel.used && requests == moved);
    book = native::State::Clear;
    // 一覧待ちが終わらない場合、取消して自分の貸出だけ返す。
    assert(Pick() == menu::Result::Ok); Frame(); panel.waiting = true;
    for (unsigned i = 0; i < 300; ++i) Frame();
    assert(panel.leaving && requests == moved); Drain();
    // 移動が拒否されてもリースは返却済みである。
    assert(Pick() == menu::Result::Ok); Frame(); Decide(1);
    result = swap::Reason::Refused; Drain();
    assert(!panel.used && requests == moved + 1 && !message.empty());
    // 終了中の保留決定は適用しない。
    assert(Pick() == menu::Result::Ok); Frame(); Decide(1);
    f.Shutdown(); Drain(); assert(requests == moved + 1);
    std::puts("player switch entry: reaction close, cancel, panel drain and move OK");
}