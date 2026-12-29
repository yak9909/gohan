#include "features/island_sessions/island_sessions.hpp"
#include "features/island_sessions/player_search.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/input_hook.hpp"
#include "game/island_search.hpp"
#include "game/island_session_clock.hpp"
#include "game/island_test_observe.hpp"
#include "game/best_friend.hpp"
#include "game/island_join.hpp"
#include "game/island_village_list.hpp"
#include "game/reaction_exit.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"

namespace gohan::features::island_sessions {
#ifdef GOHAN_DEV
// 停止ダンプから読む単一書き手の診断。終了処理で上書きしない。
[[gnu::used]] FailureSnapshot island_entry_failure{};
// 項目を押した時から一覧を開くまでに待った理由。成功後も次回の実行まで残す。
[[gnu::used]] unsigned island_entry_wait_mask{};
#endif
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
constexpr std::uint32_t RefreshMillis = 5000;
enum class Phase { Idle, AwaitMenu, Hiding, Searching, Results, Viewing, ClosingForJoin,
                   ValidatingJoin, JoinRestoring, JoinArmed, Cancelling, Restoring, Refreshing, VerificationRestoring, Verification };
Phase phase = Phase::Idle;
std::uint32_t room = 0;
unsigned waited = 0, entry_wait = 0;
bool waiting_login = false;
std::uint32_t last_refresh = 0;
bool new_requested = false;
unsigned verify_attempts = 0, verify_retry = 0;
bool held = false, searched = false, shown = false, cancel = false, b_held = true;
bool join_wired = false, joining = false;
// 復帰待ちの上限後も自分の読み込み・通信の返却が済むまでは次の試行を受けない。
bool cleanup_pending = false;
enum class FailureReason : unsigned char { Other, Connect, Search, Prepare, StartList, WaitList };
#ifdef GOHAN_DEV
unsigned result_count = 0;
#endif
Session selected{};
game::reaction_exit::Session reaction_session{};
block::Owner input_owner;
core::Signal wired, stopping, drained, exiting;
core::SpinMutex execution;

void Tell(const char *text, bool red = false) { menu::PostText(Title, text, red); }
const char *EntryMessage(search::Entry entry) {
    using E = search::Entry;
    switch (entry) {
    case E::Multiplayer: return "通信プレイ中は使えません";
    case E::Field: return "セーブ中か画面の切り替え中です";
    case E::Mode: return "島の検索設定を確認できません";
    case E::Framework: return "インターネット接続の準備ができません";
    case E::Service: return "通信の切り替えが終わりません";
    case E::Busy: return "前の検索が終了していません";
    default: return "島の検索を利用できません";
    }
}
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
    last_refresh = 0; new_requested = false;
    verify_attempts = verify_retry = 0;
#ifdef GOHAN_DEV
    result_count = 0;
#endif
    b_held = true; reaction_session={};
}
void Cancel(const char *reason = nullptr, bool red = false, FailureReason kind = FailureReason::Other) {
    if (phase == Phase::Idle || phase == Phase::Cancelling || phase == Phase::Restoring) return;
#ifdef GOHAN_DEV
    if (red) {
        island_entry_failure.phase = static_cast<unsigned>(phase);
        island_entry_failure.reason = static_cast<unsigned>(kind);
        island_entry_failure.search_state = static_cast<unsigned>(search::State());
        island_entry_failure.list_reason = (kind == FailureReason::Prepare || kind == FailureReason::StartList)
            ? static_cast<unsigned>(list::LastFailure()) : 0;
        island_entry_failure.room = room;
        island_entry_failure.rows = result_count;
        island_entry_failure.flags = (held ? 1u : 0u) | (searched ? 2u : 0u) | (shown ? 4u : 0u) | (joining ? 8u : 0u);
        island_entry_failure.frames = waited;
    }
#else
    (void)kind;
#endif
    // 検索/一覧を取り下げる。純正資源の排出後に自分の接続だけ返す。
    if (joining) join::Cancel();
    if (searched) search::Cancel();
    if (shown && list::Busy()) {
        if (list::Refreshing()) list::AbortRefresh();
        list::Cancel();
    }
    if (held) SetBlock(block::group::Everything);
    selected = {};
    phase = Phase::Cancelling;
    waited = 0;
    if (reason && !stopping.Get()) Tell(reason, red);
}
const char *ListFailure(bool prepare) {
    switch (list::LastFailure()) {
    case list::Failure::Scene: return "一覧: 画面の状態が違います";
    case list::Failure::Registry: return "一覧: 駅の登録に失敗";
    case list::Failure::Load: return "一覧: 駅の読み込みに失敗";
    case list::Failure::Relocation: return "一覧: 駅の読み込み後の確認に失敗";
    case list::Failure::Matching: return "一覧: 駅の通信準備に失敗";
    case list::Failure::Screen: return "一覧: 画面を使えません";
    case list::Failure::Heap: return "一覧: メモリ不足";
    case list::Failure::Request: return "一覧: 画面要求に失敗";
    case list::Failure::Profile: return "一覧: 画面の種類が違います";
    case list::Failure::Actor: return "一覧: 画面生成に失敗";
    case list::Failure::Install: return "一覧: 画面の設定に失敗";
    default: return prepare ? "一覧を準備できませんでした" : "一覧を開けませんでした";
    }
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
        // フレームが止まりかけても貸出は長時間保持しない。遅れた純正資源だけ排出を続ける。
        const bool module_done = list::ReleaseModule();
        const bool connection_done = search::CloseConnection();
        cleanup_pending = !module_done || !connection_done;
        if (!cleanup_pending && search::Drained() && !join::Busy()) game::best_friend::SetIslandBusy(false);
        if (stopping.Get()) drained.Set();
        return;
    }
    // プレイヤー検索の間は、同じ純正通信を入口と走査側の両方で操作しない。
    if (phase == Phase::Verification) {
        if (stopping.Get() || cancel) { player_search::Cancel(); cancel = false; }
        game::island_test_observe::Step(player_search::ExpectedSession());
        player_search::Step();
        if (!player_search::Busy()) {
            Reset();
            if (stopping.Get()) drained.Set();
        }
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
    if (press && !menu_open && (phase == Phase::AwaitMenu || phase == Phase::Hiding || phase == Phase::Searching || phase == Phase::Results || phase == Phase::Refreshing ||
                                phase == Phase::VerificationRestoring))
        Cancel("中止しました");
    // 直行開始後は、純正の移動や会話を監視側の場面条件で止めない。
    const bool travelling = phase == Phase::JoinRestoring || phase == Phase::JoinArmed;
    if ((!travelling && (!same || !game::InputControllerReady())) || state.stopping)
        Cancel("画面が変わったため中止しました", true);
    if (press && !menu_open && (phase == Phase::ClosingForJoin || phase == Phase::ValidatingJoin))
        Cancel("中止しました");

    switch (phase) {
    case Phase::Idle: break;
    case Phase::AwaitMenu:
        if (!list::CanPrepare() || !LeaseFree(state)) {
            Cancel("通常画面で使ってください",true);
        } else if (++waited > MenuWait) {
            Cancel("メニューを閉じてから実行してください",true);
        } else if (!stopping.Get() && !menu_open && InputFree()) {
            // メニューを閉じる間にフレンド接続や保存が完了することがある。
            const auto entry=search::CheckEntry();
#ifdef GOHAN_DEV
            island_entry_wait_mask |= 1u << static_cast<unsigned>(entry);
#endif
            if (entry==search::Entry::FriendLogin) {
                if (!waiting_login) Tell("本体のフレンドに接続中です。Bで中止できます");
                waiting_login=true;
                waited=entry_wait=0;
                break;
            }
            waiting_login=false;
            if (entry!=search::Entry::Ready) {
                if (entry==search::Entry::Multiplayer || entry==search::Entry::Unavailable ||
                    ++entry_wait>=MenuWait) Cancel(EntryMessage(entry),true,FailureReason::Connect);
                else if (entry_wait==1) { waited=0; Tell("接続の準備を待っています。Bで中止できます"); }
                break;
            }
            entry_wait=0;
            const auto reaction=game::reaction_exit::Close(reaction_session);
            if (reaction==game::reaction_exit::State::Unsupported) {
                Cancel("リアクション帳を閉じてください",true); break;
            }
            if (reaction!=game::reaction_exit::State::Clear || !Field(screen) ||
                !SetBlock(block::group::Everything)) break;
            // 純正帳と通常タブの復帰を待ち、ほかの画面と同時に貸出を取らない。
            if (!lease::AcquireExclusive(LeaseOwner)) {
                Cancel("下画面を借りられませんでした", true);
                break;
            }
            held = true; phase = Phase::Hiding; waited = 0;
        }
        break;
    case Phase::Hiding:
        if (!screen.screen_gone || screen.menu_open) {
            Cancel("画面が変わったため中止しました", true);
        } else if (++waited > HideWait) {
            Cancel("下画面を借りられませんでした", true);
        } else if (!stopping.Get() && state.hidden && !menu_open) {
            if (!search::CanStart() || !search::Start()) {
                Cancel("インターネット接続を開始できませんでした",true,FailureReason::Connect);
                break;
            }
            searched = true; phase = Phase::Searching; waited = 0;
            Tell(search::State()==Status::Connecting ? "インターネットに接続します。Bで中止できます" : "検索中です。Bで中止できます");
        }
        break;
    case Phase::Searching:
        // 先に場面と画面の所有を確かめ、別の通信や画面へ結果を渡さない。
        if (!screen.screen_gone || screen.menu_open || !state.hidden) {
            Cancel("画面が変わったため中止しました", true);
            break;
        }
        {
        const auto before=search::State();
        search::Step();
        if (before==Status::Connecting && search::State()==Status::Searching)
            Tell("接続しました。検索中です。Bで中止できます");
        switch (search::State()) {
        case Status::Connecting: case Status::Searching: break;
        case Status::Ready: case Status::Empty:
#ifdef GOHAN_DEV
            result_count = static_cast<unsigned>(search::Results().size());
#endif
            phase = Phase::Results; waited = 0;
            break;
        case Status::Cancelled:
            Cancel("中止しました");
            break;
        default:
            Cancel(before==Status::Connecting ? "インターネットに接続できませんでした" : "検索できませんでした",true,
                   before==Status::Connecting ? FailureReason::Connect : FailureReason::Search);
            break;
        }
        }
        break;
    case Phase::Results:
        // 表示するのは同じ場面で接続後に得た結果だけ。Startが内容をコピーするまで保持。
        // Readyの間にも接続・部屋・通信状態の変化を確認する。
        search::Step();
        if (!search::Available() || !screen.screen_gone || screen.menu_open || !state.hidden ||
            (search::State() != Status::Ready && search::State() != Status::Empty)) {
            Cancel("画面が変わったため中止しました", true);
        } else if (++waited > MenuWait) {
            Cancel(menu_open ? "メニューを閉じてから実行してください" : "一覧準備が終わりませんでした", true, FailureReason::WaitList);
        } else if (!stopping.Get() && !menu_open) {
            const auto rows = search::Results();
#ifdef GOHAN_DEV
            result_count = static_cast<unsigned>(rows.size());
#endif
            if (rows.size() > game::island_sessions::MaxSessions) Cancel("検索結果が正しくありません", true);
            else if (InputFree() && SetBlock(block::group::Everything)) {
                const auto preparation=list::Prepare();
                if (preparation==list::Preparation::Waiting) break;
                if (preparation==list::Preparation::Error) {
                    Cancel(ListFailure(true), true, FailureReason::Prepare);
                } else if (!list::Start(rows)) {
                    // 初期化が途中で失敗しても純正actorが存在するなら退場を完了する。
                    shown = list::Busy();
                    Cancel(ListFailure(false), true, FailureReason::StartList);
                } else {
                    // 開く途中は入力を保留。選択・スクロール・取消はゲーム自身へ任せる。
                    shown = true; phase = Phase::Viewing; waited = 0;
                    last_refresh = game::island_sessions::Milliseconds();
                    if (search::Limit() == 1) Tell("今の通信では1件まで調べられます");
                }
            }
        }
        break;
    case Phase::Viewing: {
        // 通信失効した古い表示からは決定しない。結果の写しは選択IDと照合する。
        search::Step();
        if ((search::State() != Status::Ready && search::State() != Status::Empty) || !search::Available() || !state.hidden) {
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
        } else if (const auto choice = list::TakeChoice(); choice != list::Choice::None) {
            if (choice == list::Choice::New && join_wired && SetBlock(block::group::Everything)) {
                new_requested = true;
                phase = Phase::ClosingForJoin; waited = 0;
            } else if (choice == list::Choice::Search && join_wired && SetBlock(block::group::Everything)) {
                // 一覧の退場後にだけ検索入力へ渡す。旧検索結果/通信/貸出は再利用しない。
                shown = false;
                search::Cancel();
                phase = Phase::VerificationRestoring; waited = 0;
            } else Cancel(choice == list::Choice::New ? "新しい島への参加は開始できません" :
                          "プレイヤー検索を開始できません", true);
        } else if (!list::Busy()) {
            if (list::LastFailure() != list::Failure::None) Cancel(ListFailure(false), true, FailureReason::StartList);
            else Cancel();
        }
        else {
            SetBlock(list::AcceptingInput() ? 0 : block::group::Everything);
            const auto elapsed = game::island_sessions::Milliseconds() - last_refresh;
            if (!menu_open && elapsed >= RefreshMillis && list::BeginRefresh()) {
                if (search::Refresh()) { phase = Phase::Refreshing; waited = 0; }
                else if (search::ConnectedForList() && search::Available() &&
                         (search::State() == Status::Ready || search::State() == Status::Empty)) {
                    // 要求自体が始まらなかった時は旧結果が有効。入力を戻し、次の間隔で再試行する。
                    list::AbortRefresh();
                    last_refresh = game::island_sessions::Milliseconds();
                } else Cancel("一覧を更新できませんでした", true, FailureReason::Search);
            }
        }
        break;
    }
    case Phase::Refreshing:
        // 更新中は古い行を確定しない。純正一覧のB/やめるだけを通す。
        list::Step();
        if (!list::Busy()) {
            Cancel(list::LastFailure() == list::Failure::None ? nullptr : ListFailure(false),
                   list::LastFailure() != list::Failure::None, FailureReason::StartList);
            break;
        }
        SetBlock(list::AcceptingInput() ? 0 : block::group::Everything);
        search::Step();
        if (!state.hidden || !search::ConnectedForList() || ++waited > MenuWait) {
            Cancel("一覧を更新できませんでした", true, FailureReason::Search);
        } else if (search::State() == Status::Ready || search::State() == Status::Empty) {
            const auto rows = search::Results();
            if (rows.size() > game::island_sessions::MaxSessions) {
                Cancel("検索結果が正しくありません", true);
            } else if (!menu_open && list::FinishRefresh(rows)) {
#ifdef GOHAN_DEV
                result_count = static_cast<unsigned>(rows.size());
#endif
                last_refresh = game::island_sessions::Milliseconds();
                phase = Phase::Viewing; waited = 0;
            }
        } else if (search::State() != Status::Searching) {
            Cancel("一覧を更新できませんでした", true, FailureReason::Search);
        }
        break;
    case Phase::VerificationRestoring: {
        if (held) SetBlock(block::group::Everything);
        if (list::Busy()) { list::Step(); break; }
        const bool module_done = list::ReleaseModule();
        const bool connection_done = search::CloseConnection();
        if (held && lease::ReleaseExclusive(LeaseOwner)) held = false;
        if (module_done && connection_done && search::Drained() && !join::Busy() &&
            !held && LeaseFree(state) && !menu_open && Field(screen) && SetBlock(0)) {
            searched = shown = false;
            // 純正の接続返却直後には通信管理の初期状態が遅れて整うことがある。
            // 入力開始の拒否は無通信のまま短時間だけ再確認する。
            if (verify_retry) --verify_retry;
            else if (player_search::Start()) phase = Phase::Verification;
            else if (++verify_attempts >= 8) {
                Tell("プレイヤー検索を開始できません", true);
                Reset();
            } else verify_retry = 15;
        }
        if (phase == Phase::VerificationRestoring && ++waited > MenuWait)
            Cancel("プレイヤー検索の画面が復帰できません", true);
        break;
    }
    case Phase::Verification: break; // 上の専用処理だけで進める
    case Phase::ClosingForJoin:
        SetBlock(block::group::Everything);
        if (list::Busy()) list::Step();
        search::Step();
        if (++waited > MenuWait || !state.hidden || !search::Available() ||
            (search::State()!=Status::Ready && !(new_requested && search::State()==Status::Empty))) {
            Cancel("参加の準備ができませんでした", true);
        } else if (!list::Busy() && TicketClosed(screen) && !menu_open) {
            // 一覧の退場完了後にだけ通信を再確認する。検索の所有を参加処理へ渡す。
            if (!(new_requested ? join::StartNew() : CanJoin(selected) && join::Start(selected))) {
                if (join::Busy()) joining = true;
                Cancel(new_requested ? "新しい島への参加は開始できません" : "この島への参加は開始できません", true);
                break;
            }
            searched = false; joining = true;
            phase = Phase::ValidatingJoin; waited = 0;
            Tell(new_requested ? "新しい島への参加を準備します。Bで中止できます" : "選んだ島の受付を再確認します。Bで中止できます");
        }
        break;
    case Phase::ValidatingJoin:
        if (!state.hidden || !TicketClosed(screen) || menu_open) {
            Cancel("画面が変わったため中止しました", true);
            break;
        }
        join::Step();
        if (join::State() == join::Status::Armed) {
            // 直行前に一覧の入力と下画面を返す。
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
        } else if (list::ReleaseModule() && search::CloseConnection() && LeaseFree(state) && SetBlock(0)) {
            if (!join::DepartNow()) { Cancel("島への接続を開始できませんでした",true); break; }
            phase = Phase::JoinArmed;
            Tell(new_requested ? "新しい島を作成しています" : "選んだ島に移動しています");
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
        list::ReleaseModule();
        search::CloseConnection();
        ReturnScreen();
        break;
    case Phase::Restoring:
        if (joining && join::Busy()) join::Step();
        if (searched && search::Busy()) search::Step();
        // 画面の復帰を待つ。部屋が変わった時はゲーム自身の画面に任せ、入力を保留し続けない。
        {
        const bool module_done=list::ReleaseModule(), connection_done=search::CloseConnection();
        const bool timeout=++waited>ReturnWait;
        cleanup_pending = !module_done || !connection_done;
        if ((LeaseFree(state) || !same || timeout) && SetBlock(0) &&
            (!searched || !search::Busy()) && (!joining || !join::Busy()) &&
            ((module_done && connection_done) || timeout)) Reset();
        }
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
        if (!screen.available || screen.menu_open || screen.keyboard_open || !list::CanPrepare() || !game::InputControllerReady()) {
            Tell("通常画面で使ってください",true);
            return menu::Result::Told;
        }
        if (cleanup_pending || !LeaseFree(lease::Status()) || search::Busy() || list::Busy() ||
            (join_wired && join::Busy())) return menu::Result::Busy;
        const auto entry=search::CheckEntry();
#ifdef GOHAN_DEV
        island_entry_wait_mask = 1u << static_cast<unsigned>(entry);
#endif
        if (entry==search::Entry::Multiplayer || entry==search::Entry::Unavailable) {
            Tell(EntryMessage(entry),true);
            return menu::Result::Told;
        }
        room = screen.room; entry_wait=0; waiting_login=false;
        game::best_friend::SetIslandBusy(true);
        phase = Phase::AwaitMenu;
        waited = 0;
        b_held = true; reaction_session={};
        if (ui::native_panels::PanelInput().Blocked()) Tell("メニューを閉じると接続します");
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
    if (ok) { Reset(); cleanup_pending=false; stopping.Set(false); drained.Set(false); wired.Set(); }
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
            player_search::Shutdown();
            if (join_wired) join::Shutdown();
            list::Shutdown();
            search::Shutdown();
            game::best_friend::SetIslandBusy(false);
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
    player_search::StopForExit();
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
    player_search::StopForExit();
    join::StopForExit();
    search::StopForExit();
    list::StopForExit();
    // 読み取り・描画を止める通知のみ。接続解除は通常の終了が担当する。
}
} // namespace gohan::features::island_sessions
