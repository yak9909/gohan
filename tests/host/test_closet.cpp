// クローゼット: ページの規則・十字の加速・開いてチャットへ戻るまでの段（旧版の振る舞いを期待値に）。
#include "features/chat/closet_session.hpp"
#include "game/closet.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan;
namespace closet = gohan::game::closet;
using features::chat::ClosetSession;
using Phase = ClosetSession::Phase;

namespace {
// ゲームと貸し出しの代役。
struct Fake {
    bool wired = true, player = true, chat_open = true, only_chat = true, chat_gone = false;
    bool armed = false, accept_open = true, present = false, gone = false, alloc_failed = false, closing = false;
    bool reopen_ok = true, waiting = false;
    std::uint32_t room = 1;
    std::uint8_t menu_state = 1;
    unsigned build_step = 0, signals = 0, shifts_before = 0, shifts_after = 0, reopened = 0, chat_end = 0;
    unsigned flags_cleared = 0, open_requests = 0;
    std::vector<std::uint32_t> items;
    unsigned initial = 0;
    std::uint32_t owners = 0, handed = 0;
    bool over_chat = true;
    int manager = 0;
} f;
void *Manager() { return &f.manager; }
const features::chat::ClosetNative native{
    [] { return f.wired; }, [] { return f.room; }, Manager, [] { return f.player; }, [] { return f.chat_open; },
    [](void *) { return f.only_chat; }, [](void *) { return f.chat_gone; }, [](std::uint32_t) { f.armed = true; },
    [] { f.armed = false; }, [] { ++f.open_requests; return f.accept_open; }, [] { return f.menu_state; },
    [] { return f.present; }, [] { const bool g = f.gone; f.gone = false; return g; }, [] { return f.build_step; },
    [] { const bool a = f.alloc_failed; f.alloc_failed = false; return a; }, [] { f.closing = true; },
    [](std::vector<std::uint32_t> &&v, unsigned i) { f.items = std::move(v); f.initial = i; },
    [] { f.items.clear(); f.initial = 0; },
    [](unsigned b, unsigned a) { f.shifts_before += b; f.shifts_after += a; }, [] { ++f.signals; },
    [] { ++f.flags_cleared; }, [](void *) { ++f.reopened; return f.reopen_ok; }, [](void *) { return f.waiting; },
    [](void *) { ++f.chat_end; },
    [](std::uint32_t o, bool chat) { f.owners |= o; f.over_chat = chat; return true; },
    [](std::uint32_t o) { f.owners &= ~o; return true; }, [](std::uint32_t) { return true; },
    [](std::uint32_t o) { f.owners &= ~o; f.handed |= o; return true; }};

ui::LeaseStatus Shown() { return {}; }
ui::LeaseStatus Hidden() {
    ui::LeaseStatus s;
    s.stage = ui::LeaseStage::Hidden; s.hidden = true; s.requested = true; s.restored = false;
    return s;
}
ClosetSession::Output Step(ClosetSession &s, const ui::LeaseStatus &status, std::uint16_t buttons = 0,
                           std::uint32_t now = 0) {
    return s.Step({buttons, false, now}, status);
}
// チャットから開いて表示まで進める。
void OpenToLive(ClosetSession &s) {
    f = Fake{};
    assert(!s.Begin(false));
    assert(f.items.size() == 10 && f.items[0] == closet::EmptyItem);
    Step(s, Shown());
    assert(s.Current() == Phase::WaitChat && f.owners == 1u << 5 && !f.over_chat);
    f.chat_open = false; f.chat_gone = true;
    Step(s, Shown());
    assert(s.Current() == Phase::WaitField);
    Step(s, Shown());
    assert(s.Current() == Phase::WaitField && !f.armed);
    Step(s, Hidden());
    assert(s.Current() == Phase::Requested && f.armed && f.open_requests == 1);
    f.menu_state = 3;
    Step(s, Hidden());
    assert(s.Current() == Phase::Requested && f.open_requests == 1); // 受理した要求は出し直さない
    f.present = true; f.build_step = 1;
    Step(s, Hidden());
    assert(s.Current() == Phase::Live);
}
} // namespace

int main() {
    // ---- 規則 ----
    assert(closet::PageCount(0) == 1 && closet::PageCount(10) == 1 && closet::PageCount(11) == 2);
    // UI の番号の基準 22、2 ページ目の 3 枠目。
    assert(closet::SlotIndex(22, 2, 24, 20) == 12);
    assert(closet::SlotIndex(22, 1, 21, 20) == -1 && closet::SlotIndex(22, 1, 32, 20) == -1);
    assert(closet::SlotIndex(22, 3, 22, 20) == -1 && closet::SlotIndex(22, 0, 22, 20) == -1);
    // 前・次は巡回。
    assert(closet::StepPage(1, 5, true) == 5 && closet::StepPage(3, 5, true) == 2);
    assert(closet::StepPage(5, 5, false) == 1 && closet::StepPage(2, 5, false) == 3);
    // 溜まった送りをまとめて。
    assert(closet::ShiftPages(1, 5, 1, 0) == 5 && closet::ShiftPages(5, 5, 0, 2) == 2 && closet::ShiftPages(3, 5, 2, 2) == 3);
    assert(closet::ShiftPages(2, 5, 0, 12) == 4);
    std::vector<std::uint32_t> v = {0x2001, 0x2002, 0x2003};
    assert(closet::PadItems(v, 2) && v.size() == 10 && v[3] == closet::EmptyItem);
    std::vector<std::uint32_t> none;
    assert(!closet::PadItems(none, 0));
    v = {1}; assert(!closet::PadItems(v, 1));

    // ---- 十字の加速 ----
    features::chat::PageRepeat r;
    assert(r.Step(1, 1000) == 1);           // 押した時に 1
    assert(r.Step(1, 1199) == 0);
    assert(r.Step(1, 1200) == 1);           // 200 ms で連続
    assert(r.Step(1, 1399) == 0 && r.Step(1, 1400) == 1);
    assert(r.Step(1, 3000) == 1 && r.Step(1, 3049) == 0 && r.Step(1, 3050) == 1); // 1,500 ms 後は 50 ms ごと
    assert(r.Step(0, 3060) == 0 && r.Step(-1, 3070) == -1); // 向きを変えたらすぐ 1

    ClosetSession s(1u << 5, native);

    // ---- 開いて、表示中に十字で送り、閉じてチャットへ戻る ----
    OpenToLive(s);
    auto out = Step(s, Hidden());
    assert(out.block == core::input_block::group::Everything); // 読み込み中は全部止める
    f.build_step = 3;
    assert(s.PausesKeyboard());
    assert(s.Publish({0x2001, 0x2002, 0x2003}, 2) && f.items.size() == 10 && f.initial == 2);
    out = Step(s, Hidden(), ClosetSession::DPadRight, 5000);
    assert(out.block == core::input_block::group::DPad && f.shifts_after == 1);
    out = Step(s, Hidden(), ClosetSession::DPadRight, 5010);
    assert(f.shifts_after == 1);
    // 表示中の B はゲームの閉じる操作（段は閉じる要求を出さない）。
    Step(s, Hidden(), ClosetSession::ButtonB);
    Step(s, Hidden(), ClosetSession::ButtonB);
    assert(!f.closing);
    // ゲームが画面を破棄した → 戻り。押していたボタンは離すまで止める。
    f.present = false; f.gone = true;
    Step(s, Hidden(), ClosetSession::ButtonB);
    assert(s.Current() == Phase::Returning && f.flags_cleared == 1 && f.items.empty() && !f.armed);
    assert(f.owners == 1u << 5); // チャットへ戻る間は隠したまま
    f.reopen_ok = false;
    out = Step(s, Shown(), ClosetSession::ButtonB);
    assert(out.block == core::input_block::group::Everything && f.reopened == 0); // 隠れていない間は出さない
    out = Step(s, Hidden(), ClosetSession::ButtonB);
    assert(f.reopened == 1 && s.Current() == Phase::Returning);
    f.reopen_ok = true;
    Step(s, Hidden());
    assert(s.Current() == Phase::ReopeningChat);
    Step(s, Hidden());
    assert(s.Current() == Phase::ReopeningChat && !f.handed);
    f.chat_open = true; f.waiting = true;
    Step(s, Hidden());
    assert(s.Current() == Phase::Off && f.handed == 1u << 5 && !f.owners && f.chat_end == 1);
    out = Step(s, Shown());
    assert(out.block == 0);

    // ---- 開く途中の B（一度離してから）で止め、チャットへ戻る ----
    f = Fake{};
    assert(!s.Begin(false));
    assert(s.Busy() && !s.PausesKeyboard()); // チャットが消えるまでキーボードの待ちは止めない
    Step(s, Shown(), ClosetSession::ButtonB); // 押したまま始めた B は効かない
    assert(s.Current() == Phase::WaitChat && !f.closing && !s.PausesKeyboard());
    Step(s, Shown());
    Step(s, Shown(), ClosetSession::ButtonB);
    assert(f.closing);
    f.chat_open = false; f.chat_gone = true;
    Step(s, Shown());
    assert(s.Current() == Phase::Returning);

    // ---- 失敗の文 ----
    f = Fake{}; s.Shutdown();
    assert(s.Begin(true) && !s.Busy()); // 別の一覧
    f.wired = false;
    assert(s.Begin(false) && !s.Busy());
    f = Fake{}; f.only_chat = false;
    assert(!s.Begin(false));
    out = Step(s, Shown());
    assert(out.error && !s.Busy() && !f.owners);
    // 要求が受理されない。
    OpenToLive(s); s.Shutdown();
    f = Fake{}; f.accept_open = false;
    assert(!s.Begin(false));
    Step(s, Shown()); f.chat_open = false; f.chat_gone = true; Step(s, Shown());
    out = Step(s, Hidden());
    assert(out.error && s.Current() == Phase::Returning);
    s.Shutdown();
    // 生成されずに待機へ戻った。
    f = Fake{};
    assert(!s.Begin(false));
    Step(s, Shown()); f.chat_open = false; f.chat_gone = true; Step(s, Shown());
    Step(s, Hidden());
    out = Step(s, Hidden());
    assert(out.error && s.Current() == Phase::Returning);
    s.Shutdown();
    // 読み込みが 600 フレームで終わらない → 閉じる要求。
    OpenToLive(s);
    for (unsigned i = 0; i < ClosetSession::LoadLimit; ++i) Step(s, Hidden());
    assert(f.closing);
    s.Shutdown();
    // 部屋が変わった → チャットへは戻らず、持ち主を返して終わる。
    OpenToLive(s);
    f.room = 2; f.present = false; f.gone = true;
    Step(s, Hidden());
    assert(s.Current() == Phase::Returning && !f.owners);
    Step(s, Hidden());
    assert(s.Current() == Phase::Off);
    // チャットの開き直しが 180 フレームで終わらず、窓も無い → 持ち主を返して終わる。
    OpenToLive(s);
    f.present = false; f.gone = true;
    Step(s, Hidden()); Step(s, Hidden());
    assert(s.Current() == Phase::ReopeningChat);
    f.chat_gone = true;
    bool told = false;
    for (unsigned i = 0; i <= ClosetSession::WaitLimit; ++i) told |= Step(s, Hidden()).error != nullptr;
    assert(told && s.Current() == Phase::Off && !f.owners);
    std::puts("test_closet: ok");
    return 0;
}
