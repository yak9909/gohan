#include "features/island_sessions/island_sessions.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/input_hook.hpp"
#include "game/island_search.hpp"
#include "game/island_join.hpp"
#include "game/island_village_list.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"

namespace gohan::features::island_sessions {
namespace {
namespace search = game::island_search;
namespace list = game::island_village_list;
namespace join = game::island_join;
using game::island_sessions::Session;
using game::island_sessions::CanJoin;
namespace block = core::input_block;
namespace lease = ui::bottom_screen_lease;
using Status = search::Status;
constexpr const char *Title = "オンライン島";
constexpr std::uint32_t LeaseOwner = 1u << 11;
constexpr unsigned MenuWait = 600, HideWait = 180, ReturnWait = 180;
enum class Phase { Idle, AwaitMenu, Hiding, Searching, Results, Viewing, ClosingForJoin,
                   ValidatingJoin, JoinRestoring, JoinArmed, Cancelling, Restoring };
Phase phase = Phase::Idle;
std::uint32_t room = 0;
unsigned waited = 0;
bool held = false, searched = false, shown = false, cancel = false, b_held = true;
bool join_wired = false, joining = false;
Session selected{};
block::Owner input_owner;
core::Signal wired, stopping, drained, exiting;
core::SpinMutex execution;

void Tell(const char *text, bool red = false) { menu::PostText(Title, text, red); }
bool SetBlock(block::Mask mask) {
    const auto r = block::Global().Set(input_owner, {mask, 0});
    return r == block::Result::Ok || r == block::Result::Unchanged;
}
bool InputFree() {
    block::Mask others = 0;
    return game::InputControllerReady() && block::Global().ReadOthers(input_owner, others) &&
           !(others & ~block::part::Select);
}
bool Field(const game::BottomScreenSnapshot &s) {
    return s.available && s.field_ready && s.screen_gone && !s.menu_open && !s.keyboard_open;
}
// 一覧を閉じても貸出中は通常タブが待機中のことがある。復帰は再検索の後。
bool TicketClosed(const game::BottomScreenSnapshot &s) {
    return s.available && s.screen_gone && !s.menu_open && !s.keyboard_open && list::Available();
}
bool LeaseFree(const ui::LeaseStatus &s) {
    return s.drained && s.restored && !s.requested && !s.hidden && !s.restoring && !s.stopping;
}
void Reset() {
    phase = Phase::Idle;
    room = 0;
    waited = 0;
    held = searched = shown = cancel = joining = false;
    selected = {};
    b_held = true;
}
void Cancel(const char *reason = nullptr, bool red = false) {
    if (phase == Phase::Idle || phase == Phase::Cancelling || phase == Phase::Restoring) return;
    // 純正一覧を開く前は検索の破棄だけ。通常の村リストや接続には触らない。
    if (joining) join::Cancel();
    if (searched) search::Cancel();
    if (shown && list::Busy()) list::Cancel();
    if (held) SetBlock(block::group::Everything);
    selected = {};
    phase = Phase::Cancelling;
    waited = 0;
    if (reason && !stopping.Get()) Tell(reason, red);
}
void ReturnScreen() {
    // 純正の退場が終わるまでは貸出を返さない。通信の残りは一覧資源に依存しない。
    if (shown && list::Busy()) return;
    if (held && !lease::ReleaseExclusive(LeaseOwner)) return;
    held = false;
    phase = Phase::Restoring;
    waited = 0;
}
void StepLocked() {
    if (phase == Phase::Idle) {
        if (stopping.Get()) drained.Set();
        return;
    }
    if (stopping.Get() || cancel) Cancel(joining ? "参加予約の中止を要求しました" : "中止しました");
    const auto screen = game::ReadBottomScreen();
    const auto state = lease::Status();
    const bool menu_open = ui::native_panels::PanelInput().Blocked();
    const bool same = screen.available && screen.room == room;
    const bool b = menu_open || (game::ReadInputSnapshot().buttons & block::part::B);
    const bool press = b && !b_held;
    b_held = b;

    // Bを閉じる操作に使った時は、離してから新しいBだけを取る。検索・開く前だけが対象。
    if (press && !menu_open && (phase == Phase::Hiding || phase == Phase::Searching || phase == Phase::Results))
        Cancel("中止しました");
    // 港へ進む予約後は、純正の移動や会話を監視側だけの駅条件で止めない。
    const bool travelling = phase == Phase::JoinRestoring || phase == Phase::JoinArmed;
    if ((!travelling && (!same || !game::InputControllerReady())) || state.stopping)
        Cancel("画面が変わったため中止しました", true);
    if (press && !menu_open && (phase == Phase::ClosingForJoin || phase == Phase::ValidatingJoin))
        Cancel("中止しました");

    switch (phase) {
    case Phase::Idle: break;
    case Phase::AwaitMenu:
        if (!Field(screen) || !list::Available() || !LeaseFree(state)) {
            Cancel("駅の通常画面で使ってください", true);
        } else if (!search::Available()) {
            Cancel("通信できる状態ではありません", true);
        } else if (++waited > MenuWait) {
            Cancel("メニューを閉じてから実行してください", true);
        } else if (!stopping.Get() && !menu_open && InputFree() && SetBlock(block::group::Everything)) {
            // ほかの画面と同時に貸出を取らない。入力は検索・退場待ちの間だけ保留する。
            if (!lease::AcquireExclusive(LeaseOwner)) {
                Cancel("下画面を借りられませんでした", true);
                break;
            }
            held = true; phase = Phase::Hiding; waited = 0;
        }
        break;
    case Phase::Hiding:
        if (!screen.screen_gone || screen.menu_open || !list::Available()) {
            Cancel("画面が変わったため中止しました", true);
        } else if (++waited > HideWait) {
            Cancel("下画面を借りられませんでした", true);
        } else if (!stopping.Get() && state.hidden && !menu_open) {
            if (!search::Available() || !search::Start()) {
                Cancel("ベストフレンド通信をONにして接続を待ってください", true);
                break;
            }
            searched = true; phase = Phase::Searching; waited = 0;
            Tell("検索中です。Bで中止できます");
        }
        break;
    case Phase::Searching:
        // 先に場面と画面の所有を確かめ、別の通信や画面へ結果を渡さない。
        if (!screen.screen_gone || screen.menu_open || !state.hidden || !list::Available()) {
            Cancel("画面が変わったため中止しました", true);
            break;
        }
        search::Step();
        switch (search::State()) {
        case Status::Connecting: case Status::Searching: break;
        case Status::Ready:
            phase = Phase::Results; waited = 0;
            break;
        case Status::Empty:
            Cancel("セッションは見つかりませんでした");
            break;
        case Status::Cancelled:
            Cancel("中止しました");
            break;
        default:
            Cancel("検索できませんでした", true);
            break;
        }
        break;
    case Phase::Results:
        // 表示するのは同じ駅で得た結果だけ。Startが内容をコピーするまでは検索結果を保持。
        // Readyの間にも接続・部屋・通信状態の変化を確認する。
        search::Step();
        if (!search::Available() || !screen.screen_gone || screen.menu_open || !state.hidden || !list::Available() ||
            search::State() != Status::Ready) {
            Cancel("画面が変わったため中止しました", true);
        } else if (++waited > MenuWait) {
            Cancel("メニューを閉じてから実行してください", true);
        } else if (!stopping.Get() && !menu_open) {
            const auto rows = search::Results();
            if (rows.empty()) Cancel("セッションは見つかりませんでした");
            else if (rows.size() > game::island_sessions::MaxSessions) Cancel("検索結果が正しくありません", true);
            else if (InputFree() && SetBlock(block::group::Everything)) {
                if (!list::Start(rows)) {
                    Cancel("一覧を開けませんでした", true);
                } else {
                    // 開く途中は入力を保留。選択・スクロール・取消はゲーム自身へ任せる。
                    shown = true; phase = Phase::Viewing; waited = 0;
                    if (search::Limit() == 1) Tell("今の通信では1件まで調べられます");
                }
            }
        }
        break;
    case Phase::Viewing: {
        // 通信失効した古い表示からは決定しない。結果の写しは選択IDと照合する。
        search::Step();
        if (search::State() != Status::Ready || !search::Available() || !state.hidden) {
            Cancel("通信または画面が変わったため中止しました", true);
            break;
        }
        list::Step();
        Session answer;
        if (list::TakeConfirmed(answer)) {
            bool found = false;
            for (const auto &row : search::Results())
                if (row.id == answer.id && CanJoin(row) && CanJoin(answer)) {
                    selected = row; found = true; break;
                }
            if (!found || !join_wired || !SetBlock(block::group::Everything)) {
                Cancel("この島への参加は開始できません", true);
                break;
            }
            phase = Phase::ClosingForJoin; waited = 0;
        } else if (!list::Busy()) Cancel();
        else SetBlock(list::AcceptingInput() ? 0 : block::group::Everything);
        break;
    }
    case Phase::ClosingForJoin:
        SetBlock(block::group::Everything);
        if (list::Busy()) list::Step();
        if (++waited > MenuWait || !state.hidden || !search::Available()) {
            Cancel("参加の準備ができませんでした", true);
        } else if (!list::Busy() && TicketClosed(screen) && !menu_open) {
            // 一覧の退場完了後にだけ通信を再確認する。検索の所有を参加処理へ渡す。
            if (!CanJoin(selected) || !join::Start(selected)) {
                Cancel("この島への参加は開始できません", true);
                break;
            }
            searched = false; joining = true;
            phase = Phase::ValidatingJoin; waited = 0;
            Tell("選んだ島の受付を再確認します。Bで中止できます");
        }
        break;
    case Phase::ValidatingJoin:
        if (!state.hidden || !TicketClosed(screen) || menu_open) {
            Cancel("画面が変わったため中止しました", true);
            break;
        }
        join::Step();
        if (join::State() == join::Status::Armed) {
            // 純正の港の会話と出発をユーザー自身が操作できるように入力と下画面を返す。
            if (!lease::ReleaseExclusive(LeaseOwner)) break;
            held = false; phase = Phase::JoinRestoring; waited = 0;
        } else if (join::State() != join::Status::Validating) {
            Cancel("選んだ島は現在参加できません", true);
        }
        break;
    case Phase::JoinRestoring:
        join::Step();
        if (join::State() != join::Status::Armed) {
            Cancel("参加予約を続けられません", true);
        } else if (LeaseFree(state) && SetBlock(0)) {
            phase = Phase::JoinArmed;
            Tell("かっぺいからオンライン島へ。再実行で予約取消");
        } else if (++waited > ReturnWait) {
            Cancel("画面が復帰できないため予約を中止しました", true);
        }
        break;
    case Phase::JoinArmed:
        join::Step();
        if (join::State() == join::Status::Armed || join::State() == join::Status::Validating) break;
        if (join::Busy()) break;
        if (join::State() == join::Status::Started)
            Tell("指定した島への参加処理をゲームに渡しました");
        else if (join::State() == join::Status::Cancelled)
            Tell("参加予約を中止しました");
        else
            Tell("選んだ島には参加できませんでした", true);
        Reset();
        break;
    case Phase::Cancelling:
        if (held) SetBlock(block::group::Everything);
        if (joining) join::Step();
        if (searched && search::Busy()) search::Step();
        if (shown && list::Busy()) {
            list::Step();
            if (list::Busy()) break;
        }
        ReturnScreen();
        break;
    case Phase::Restoring:
        if (joining && join::Busy()) join::Step();
        if (searched && search::Busy()) search::Step();
        // 画面の復帰を待つ。部屋が変わった時はゲーム自身の画面に任せ、入力を保留し続けない。
        if ((LeaseFree(state) || !same || ++waited > ReturnWait) && SetBlock(0) &&
            (!searched || !search::Busy()) && (!joining || !join::Busy())) Reset();
        break;
    }
    if (phase == Phase::Idle && stopping.Get()) drained.Set();
}
void Step() {
    if (!wired.Get() || exiting.Get() || !execution.TryLock()) return;
    if (wired.Get() && !exiting.Get()) StepLocked();
    execution.Unlock();
}
menu::Result Run() {
    if (!wired.Get() || stopping.Get() || exiting.Get()) return menu::Result::Unsupported;
    if (!execution.TryLock()) return menu::Result::Busy;
    const auto result = [] {
        if (!wired.Get() || stopping.Get()) return menu::Result::Unsupported;
        if (phase == Phase::Cancelling || phase == Phase::Restoring) return menu::Result::Busy;
        if (phase != Phase::Idle) {
            cancel = true;
            return menu::Result::Ok;
        }
        const auto screen = game::ReadBottomScreen();
        if (!Field(screen) || !list::Available() || !game::InputControllerReady()) {
            Tell("駅の通常画面で使ってください", true);
            return menu::Result::Told;
        }
        if (!LeaseFree(lease::Status()) || search::Busy() || list::Busy() ||
            (join_wired && join::Busy())) return menu::Result::Busy;
        if (!search::Available()) {
            Tell("ベストフレンド通信をONにして接続を待ってください", true);
            return menu::Result::Told;
        }
        room = screen.room;
        phase = Phase::AwaitMenu;
        waited = 0;
        b_held = true;
        if (ui::native_panels::PanelInput().Blocked()) Tell("メニューを閉じると検索します");
        return menu::Result::Ok;
    }();
    execution.Unlock();
    return result;
}
bool RemoveFrame() {
    for (unsigned i = 0; i < 32; ++i) {
        const auto result = core::frame::Global().Remove(Step).result;
        if (result == core::frame::Result::Queued || result == core::frame::Result::Unchanged) return true;
    }
    return false;
}
bool Wire() {
    if (exiting.Get() || !execution.TryLock()) return false;
    if (wired.Get()) { execution.Unlock(); return true; }
    const bool search_ok = search::Wire();
    const bool list_ok = search_ok && list::Wire();
    if (!search_ok || !list_ok) {
        if (search_ok) search::Shutdown();
        execution.Unlock();
        return true; // 対応しない版では、この項目だけ使えない。
    }
    join_wired = join::Wire();
    if (exiting.Get()) {
        if (join_wired) join::Shutdown();
        list::Shutdown(); search::Shutdown(); execution.Unlock(); return false;
    }
    if (block::Global().Acquire("island sessions", input_owner) != block::Result::Ok) {
        if (join_wired) join::Shutdown();
        list::Shutdown(); search::Shutdown(); execution.Unlock(); return false;
    }
    const auto result = core::frame::Global().Add(Step, 120).result;
    const bool ok = result == core::frame::Result::Queued || result == core::frame::Result::Unchanged;
    if (ok) { Reset(); stopping.Set(false); drained.Set(false); wired.Set(); }
    else {
        block::Global().Release(input_owner);
        if (join_wired) join::Shutdown();
        list::Shutdown(); search::Shutdown();
    }
    execution.Unlock();
    return ok;
}
void Finalize() {
    // Step/Run の実行中に接続や入力枠を破棄しない。フレーム停止中にも待ち続けない。
    for (unsigned n = 0; n < 32; ++n) {
        if (!execution.TryLock()) {
            game::BottomScreenWait(1);
            continue;
        }
        if (wired.Take()) {
            RemoveFrame();
            if (join_wired) join::Shutdown();
            list::Shutdown();
            search::Shutdown();
            // Busyの一覧を他の画面へ貸し出さない。ゲームの停止時は純正の破棄に任せる。
            if (!list::Busy()) {
                for (unsigned i = 0; i < 32; ++i)
                    if (lease::ReleaseExclusive(LeaseOwner)) break;
            }
            for (unsigned i = 0; i < 32; ++i)
                if (block::Global().Release(input_owner) == block::Result::Ok) break;
        }
        execution.Unlock();
        return;
    }
    // 退避中のゲーム処理を無理に破壊しない。終了の印は残し、新規操作は拒否する。
    exiting.Set();
    RemoveFrame();
    join::StopForExit();
    search::StopForExit();
    list::StopForExit();
}
void Shutdown() {
    if (!wired.Get()) return;
    stopping.Set();
    for (unsigned i = 0; i < 180 && !drained.Get() && !exiting.Get(); ++i) game::BottomScreenWait(17);
    Finalize();
}
const menu::Bound bindings[]{GOHAN_ITEM(menu::MenuId::GameIslandSessions, menu::Trigger{.run = Run})};
const core::Feature feature{"island_sessions", Wire, Shutdown, core::ShutdownStage::GameHooks};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
void StopForExit() {
    stopping.Set();
    if (!exiting.RaiseOnce()) return;
    join::StopForExit();
    search::StopForExit();
    list::StopForExit();
    // 読み取り・描画を止める通知のみ。接続解除は通常の終了が担当する。
}
} // namespace gohan::features::island_sessions
