#include "game/island_keyboard.hpp"
#include "features/island_sessions/player_search.hpp"
#include "features/island_sessions/player_search_model.hpp"
#include "core/input_block.hpp"
#include "core/format.hpp"
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/input_hook.hpp"
#include "game/island_join.hpp"
#include "game/island_search.hpp"
#include "game/island_session_clock.hpp"
#include "game/island_test_trip.hpp"
#include "game/island_test_observe.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "ui/native_panels.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include <utility>
#include <vector>
#include <string>

namespace gohan::features::island_sessions::player_search {
namespace {
namespace browse=game::island_search;
namespace join=game::island_join;
namespace trip=game::island_test_trip;
namespace obs=game::island_test_observe;
namespace identity=game::island_identity;
namespace panel=ui::native_panels;
using detail::Entry;
using detail::Edit;
using obs::Event;
constexpr const char *Title="プレイヤー検索";
constexpr unsigned UiWait=10000;
enum class Phase { Idle, Input, Confirm, Delay, Browse, Validate, PortReturn, Port, Observe, Return, Drain, MatchFinish };
Phase phase=Phase::Idle;
detail::Editor editor;
detail::MatchWatch watch;
trip::Owner owner;
std::uint32_t when=0, panel_gen=0;
bool shown=false, ask=false, borrowed=false, reserved=false, next_room=false, travelled=false, entered=false, b_held=true;
unsigned answer=0; // 0=待ち、1=取消、2=同意
core::Signal exiting;
std::uint32_t Now() { return game::island_sessions::Milliseconds(); }
bool Elapsed(unsigned ms) { return Now()-when>=ms; }
void SetPhase(Phase p) { phase=p; when=Now(); }
void Tell(const char *s, bool red=false) { if (!exiting.Get()) menu::PostText(Title,s,red); }
bool SamePanel() { return panel_gen && panel::Choices().Generation()==panel_gen; }
bool Free() {
    const auto s=ui::bottom_screen_lease::Status();
    return s.restored && s.drained && !s.requested && !s.hidden && !s.restoring && !s.stopping &&
        !panel::Choices().InUse() && !panel::Catalog().InUse();
}
bool Field() {
    const auto s=game::ReadBottomScreen();
    return game::InputControllerReady() && s.available && s.field_ready && s.screen_gone && !s.menu_open && !s.keyboard_open &&
        !panel::PanelInput().Blocked();
}
void ClosePanel() { if (SamePanel() && panel::Choices().InUse()) panel::Choices().Close(); shown=false; }
void ClearClosedPanel() {
    if (SamePanel() && !panel::Choices().InUse()) panel::Choices().Content().Prepare({},-1);
}
void Answer(bool yes);
void CloseAsk() { if (ask && !answer) menu::CancelAskFor(Answer); ask=false; }
void Reset(bool frame=true) {
    if (frame) { ClosePanel(); ClearClosedPanel(); CloseAsk(); }
    shown=ask=false; panel_gen=0;
    editor={}; watch.Reset(); owner={}; answer=0;
    borrowed=reserved=next_room=travelled=entered=false; b_held=true;
    if (frame) obs::SetScanning(false);
    phase=Phase::Idle; when=0;
}
void Answer(bool yes) {
    if (phase==Phase::Confirm && ask && !exiting.Get()) answer=yes ? 2u : 1u;
}
void NoticeRoom(const char *prefix, bool red=false) {
    char text[core::limits::MenuText];
    core::TextWriter writer(text,sizeof(text));
    writer.Append(prefix).Append(identity::HexId(editor.plan.Current()).data());
    Tell(text,red);
}
namespace keyboard=game::island_keyboard;
namespace lease=ui::bottom_screen_lease;
constexpr unsigned InputLease=1u<<11; // 一覧と同じ所有者。完全返却後だけ再取得する。
bool leased=false, completed=false;
keyboard::Result keyResult{};
std::uint32_t keyValue=0;
bool KeyStep(bool cancel) {
    if (!leased) {
        if (cancel) return true;
        if (!Free() || !Field() || !lease::AcquireExclusive(InputLease)) {
            if (Elapsed(UiWait)) { Tell("入力画面を開けませんでした",true); SetPhase(Phase::Drain); }
            return false;
        }
        leased=true; completed=false; keyValue=0; when=Now();
    }
    if (!completed && !keyboard::Active()) {
        if (cancel || Elapsed(UiWait)) { keyResult=keyboard::Result::Cancel; completed=true; }
        else if (!lease::Status().hidden) return false;
        else if (!keyboard::Open()) { keyResult=keyboard::Result::Error; completed=true; }
        else Tell(editor.entry==Entry::Target ? "住人IDを16進数8文字で入力" : "セッションIDを16進数8文字で入力");
    }
    if (!completed) {
        keyResult=keyboard::Poll(keyValue,cancel);
        completed=keyResult!=keyboard::Result::Waiting;
    }
    if (!completed || !lease::ReleaseExclusive(InputLease)) return false;
    leased=false; when=Now();
    if (cancel) return true;
    if (keyResult!=keyboard::Result::Submit) {
        if (keyResult==keyboard::Result::Error) Tell("入力画面を開けませんでした",true);
        SetPhase(Phase::Drain);
    } else if (editor.Submit(keyValue,owner.key)==Edit::Invalid) Tell("IDが無効か重複しています。入れ直してください",true);
    keyValue=0;
    return true;
}
bool ShowEditor() {
    if (!Free() || !Field()) return false;
    std::vector<std::u16string> rows;
    int cancel_row;
    if (editor.plan.count<detail::MaxRooms) {
        rows={u"島IDを追加",u"検索を開始",u"やめる"};
        cancel_row=2;
    } else {
        rows={u"検索を開始",u"やめる"};
        cancel_row=1;
    }
    if (!panel::Choices().Show(std::move(rows),cancel_row)) return false;
    panel_gen=panel::Choices().Generation(); shown=true; when=Now();
    return true;
}
// 先に始めた自分の検索だけを取り下げる。予約が引き継いだ検索はjoinが担当。
void EndBrowse() { if (borrowed) { browse::Cancel(); borrowed=false; } }
void Drain(bool retry) {
    EndBrowse(); next_room=retry;
    if (reserved && join::Busy() && join::State()!=join::Status::Started) join::Cancel();
    SetPhase(Phase::Drain);
}
void Return(bool retry, const char *reason, bool red=false) {
    next_room=retry; obs::Mark(Event::ExitRequested);
    Tell(reason,red); SetPhase(Phase::Return);
}
void Fail(const char *why) {
    ClosePanel(); CloseAsk(); obs::Mark(Event::Error); Tell(why,true); Drain(false);
}
void StopRequest() {
    if (phase==Phase::Idle) return;
    if (phase==Phase::Drain || phase==Phase::Return || phase==Phase::MatchFinish) {
        if (next_room) {
            next_room=false; obs::Mark(Event::CancelRequested);
            Tell("次の検索を中止しました");
        }
        return;
    }
    if (phase==Phase::Input || phase==Phase::Confirm) {
        ClosePanel(); CloseAsk(); next_room=false; SetPhase(Phase::Drain);
        Tell("中止しました"); return;
    }
    obs::Mark(Event::CancelRequested);
    if (trip::Read(owner)==trip::Phase::Island || entered || travelled) {
        EndBrowse();
        if (reserved && join::Busy() && join::State()!=join::Status::Started) join::Cancel();
        Return(false,"中止しました。かっぺいから通常の手順で帰ってください");
    } else {
        Tell("中止しました"); Drain(false);
    }
}
bool NativeDrained() {
    if (reserved && join::Busy()) join::Step();
    // 取消された純正jobのフレーム排出は上限とは別に確認する。
    if (!reserved && browse::Busy()) browse::Step();
    const bool connection=browse::CloseConnection();
    return !join::Busy() && connection && browse::Drained();
}
void Next() {
    editor.plan.Next(); watch.Reset(); reserved=borrowed=travelled=entered=false;
    SetPhase(Phase::Delay);
}
}
bool Start() {
    if (exiting.Get() || Busy() || !Free() || !Field() || !trip::Capture(owner)) return false;
    editor={}; watch.Reset(); panel_gen=0;
    answer=0; ask=shown=reserved=borrowed=next_room=travelled=entered=false; b_held=true;
    obs::SetScanning(true); SetPhase(Phase::Input);
    Tell("自分の管理する同意済みのテスト島だけを指定してください");

    return true;
}
bool Busy() { return phase!=Phase::Idle; }
std::uint32_t ExpectedSession() { return reserved ? editor.plan.Current() : 0; }
void Cancel() { if (!exiting.Get()) StopRequest(); }
void StopForExit() { exiting.Set(); }
void Shutdown() {
    // 終了の別スレッドでは共有UIや観測を書かない。親の純正終了処理に任せる。
    exiting.Set(); Reset(false);
}
void Step() {
    if (!Busy() || exiting.Get()) return;
    const auto trip_phase=trip::Read(owner);
    const bool b=(game::ReadInputSnapshot().buttons&core::input_block::part::B)!=0;
    const bool press=b && !b_held; b_held=b;
    // 入力と確認のBは純正の取消に任せる。通常の会話・移動中のBとは競合させない。
    if (press && Field() && phase!=Phase::Input && phase!=Phase::Confirm &&
        phase!=Phase::MatchFinish) {
        StopRequest(); return;
    }
    if (press && phase==Phase::Input && !shown && !leased) { StopRequest(); return; }
    if (trip_phase==trip::Phase::OtherOwner && phase!=Phase::Drain) {
        ClosePanel(); CloseAsk(); Fail("本人が変わったため中止しました"); return;
    }
    switch (phase) {
    case Phase::Idle: break;
    case Phase::Input:
        if (editor.entry!=Entry::More) { KeyStep(false); break; }
        if (panel_gen && !SamePanel()) { Fail("別の画面が開いたため中止しました"); break; }
        if (!shown) {
            if (ShowEditor()) break;
            if (Elapsed(UiWait)) Fail("入力画面を開けませんでした");
        } else {
            auto &p=panel::Choices();
            const int row=p.Content().TakeDecision();
            if (row>=0) {
                ClosePanel(); when=Now();
                const auto result=editor.Decide(row,owner.key);
                if (result==Edit::Cancel) { StopRequest(); break; }
                if (result==Edit::Invalid) Tell("IDが無効か重複しています。入れ直してください",true);

                if (result==Edit::Confirm) SetPhase(Phase::Confirm);
            } else if (!p.InUse() || (p.Waiting() && Elapsed(UiWait))) {
                Fail("入力画面が消えました");
            }
        }
        break;
    case Phase::Confirm:
        if (!ask) {
            if (Free()) ClearClosedPanel();
            if (Free() && Field() && menu::Ask({"指定した島へ直行します。帰りはかっぺいを利用してください。","開始",Answer})) {
                ask=true; when=Now();
            } else if (Elapsed(UiWait)) Fail("確認画面を開けませんでした");
        } else if (!answer && (!menu::Asking(Answer) || Elapsed(120000))) { CloseAsk(); StopRequest(); }
        else if (answer==1) { CloseAsk(); StopRequest(); }
        else if (answer==2) {
            CloseAsk(); obs::Clear(); obs::Mark(Event::Start);
            SetPhase(Phase::Delay);
            Tell("指定した島だけを検索します。Bで中止できます");
        }
        break;
    case Phase::Delay:
        if (trip_phase==trip::Phase::Island || Elapsed(600000)) {
            Fail("通常の画面で検索を再開できませんでした"); break;
        }
        if (trip_phase!=trip::Phase::Home || !Free() || !Field()) break;
        if (!Elapsed(detail::Interval)) break;
        if (!editor.plan.Current() || !browse::CanStart() || !browse::Start()) {
            Fail("指定した島の検索を開始できませんでした"); break;
        }
        borrowed=true; SetPhase(Phase::Browse);
        NoticeRoom("検索する島: ");
        break;
    case Phase::Browse:
        browse::Step();
        if (browse::State()==browse::Status::Connecting || browse::State()==browse::Status::Searching) break;
        if (browse::State()==browse::Status::Ready) {
            detail::Session selected;
            if (detail::Select(editor.plan,browse::Results(),selected)) {
                if (join::Start(selected)) {
                    reserved=true; borrowed=false; obs::Mark(Event::Reserved);
                    SetPhase(Phase::Validate); break;
                }
            }
        }
        if (browse::State()==browse::Status::Error || browse::State()==browse::Status::Cancelled)
            Fail("通信の検索に失敗しました");
        else { Tell("指定した島は現在参加できません。次を調べます"); Drain(true); }
        break;
    case Phase::Validate:
        join::Step();
        if (join::State()==join::Status::Armed) SetPhase(Phase::PortReturn);
        else if (join::State()!=join::Status::Validating) {
            Tell("指定した島の受付を確認できませんでした"); Drain(true);
        }
        break;
    case Phase::PortReturn:
        join::Step();
        if (join::State()!=join::Status::Armed) { Fail("参加予約が失効しました"); break; }
        if (browse::CloseConnection() && browse::Drained() && Free() && Field()) {
            if (!join::DepartNow()) { Fail("島への接続を開始できませんでした"); break; }
            SetPhase(Phase::Port);
            NoticeRoom("予約した島: ");
            Tell("指定した島に移動しています");
        } else if (Elapsed(UiWait)) Fail("接続を返せないため中止しました");
        break;
    case Phase::Port:
        join::Step();
        if (trip_phase==trip::Phase::Travelling || trip_phase==trip::Phase::Island) travelled=true;
        if (join::State()==join::Status::Started) {
            obs::Mark(Event::JoinAccepted);
            SetPhase(Phase::Observe); watch.Reset();
        }
        else if (!join::Busy() && join::State()!=join::Status::Armed) {
            if (trip_phase==trip::Phase::Island) Return(false,"予約した島を確認できません。通常の手順で帰ってください",true);
            else { Tell("参加予約を完了できませんでした"); Drain(true); }
        }
        break;
    case Phase::Observe:
        if (join::Busy()) join::Step();
        if (trip_phase==trip::Phase::Home) {
            if (entered || travelled) obs::Mark(Event::ExitComplete);
            Tell("入室後の情報を確認できませんでした",true); Drain(true); break;
        }
        if (trip_phase!=trip::Phase::Island) {
            watch.Reset();
            if (Elapsed(300000)) Fail("参加後の状態を確認できませんでした");
            break;
        }
        if (!entered) { entered=true; when=Now(); }
        {
            identity::VerifiedSnapshot v{};
            detail::Sample s{};
            if (identity::ReadVerified(v,editor.plan.Current())) {
                s.session=v.snapshot.session; s.own=v.own; s.eligible=v.Eligible(); s.ready=v.ready; s.complete=v.Complete();
                for (unsigned i=0;i<4;++i) s.ids[i]=v.snapshot.players[i].id;
            }
            const auto evidence=watch.Read(editor.plan,s,Now());
            if (evidence==detail::Evidence::Match) {
                obs::Mark(Event::Match); NoticeRoom("一致しました。島: ");
                next_room=false; SetPhase(Phase::MatchFinish);
            } else if (evidence==detail::Evidence::NotFound) {
                obs::Mark(Event::NotFound);
                Return(true,"一致しませんでした。かっぺいから通常の手順で帰ってください");
            } else if (Elapsed(detail::ObserveTimeout)) {
                obs::Mark(Event::Error);
                Return(false,"受信済み情報を確認できません。通常の手順で帰ってください",true);
            }
        }
        break;
    case Phase::Return:
        if (join::Busy()) join::Step();
        if (trip_phase==trip::Phase::Home && NativeDrained()) {
            if (entered || travelled) obs::Mark(Event::ExitComplete);
            if (next_room) Next(); else Reset();
        }
        break;
    case Phase::Drain:
        if (leased && !KeyStep(true)) break;
        if (SamePanel() && panel::Choices().InUse() && !Elapsed(UiWait)) break;
        if (!NativeDrained()) break;
        if (trip_phase==trip::Phase::Island || (travelled && trip_phase!=trip::Phase::Home && trip_phase!=trip::Phase::OtherOwner)) {
            Return(next_room,"かっぺいから通常の手順で帰ってください"); break;
        }
        if (next_room) {
            if (trip_phase==trip::Phase::Home) Next();
        } else Reset();
        break;
    case Phase::MatchFinish:
        if (!join::Busy() || (join::Step(), !join::Busy())) Reset();
        break;
    }
}
}
