#include "features/island_sessions/island_sessions.hpp"
#include "features/island_sessions/player_search.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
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
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>
#include <thread>

using namespace gohan;
namespace search = game::island_search;
namespace list = game::island_village_list;
namespace join = game::island_join;
namespace types = game::island_sessions;
namespace lease = ui::bottom_screen_lease;
namespace block = core::input_block;

namespace {
game::BottomScreenSnapshot bottom;
ui::LeaseStatus lease_state;
bool wire_search = true, wire_list = true, network = true, station = true, input_ready = true;
bool connected=true, connect_owned=false, connect_finish=false, connect_error=false;
bool module_wait=false, module_error=false, module_owned=false, deny_module_release=false;
list::Failure list_failure=list::Failure::None;
unsigned prepare_calls=0;
bool partial_actor=false;
unsigned net_starts=0, net_closes=0, module_starts=0, module_closes=0;
game::reaction_exit::State reaction=game::reaction_exit::State::Clear;
bool native_pending = false, list_busy = false, list_close = false, list_accepting = false, deny_list = false;
bool search_wired = false, list_wired = false, owner = false;
bool deny_acquire = false, deny_release = false;
std::uint16_t input_buttons = 0;
search::Status status = search::Status::Idle;
std::array<types::Session, types::MaxSessions> data{}, copy{};
std::size_t size = 0, copied = 0;
types::Session confirmation{}, join_target{};
bool confirmed = false, join_wire = false;
bool refreshing = false, deny_refresh = false, delay_finish = false, reject_refresh = false;
bool friend_busy = false;
bool verify_busy=false, verify_allowed=true, verify_cancelled=false;
std::uint32_t verify_expected=0;
#ifdef GOHAN_DEV
std::uint32_t observed_expected=0;
#endif
unsigned verify_starts=0, verify_steps=0, verify_exits=0, verify_shutdowns=0;
list::Choice choice = list::Choice::None;
std::uint32_t clock_ms = 0;
unsigned refresh_starts = 0, refresh_finishes = 0, new_starts = 0;
join::Status join_status = join::Status::Idle;
unsigned join_starts = 0, join_steps = 0, join_cancels = 0, join_shutdown = 0, join_exits = 0;
unsigned limit = 18, pending_polls = 0;
std::atomic<bool> stall{false}, entered{false}, release_stall{false};
unsigned search_starts = 0, search_steps = 0, search_cancels = 0, search_shutdown = 0, exit_signal = 0;
unsigned list_starts = 0, list_steps = 0, list_cancels = 0, list_shutdown = 0, list_exit_signal = 0, wait_calls = 0;
std::string message;
menu::Result (*run)() = nullptr;
void Frame() { core::frame::Dispatch(); }
void Menu(bool open) { ui::native_panels::PanelInput().Block(open); }
block::Mask InputMask() {
    block::Effective value;
    std::uint32_t generation = 0;
    assert(block::Global().Read(value, generation) != core::MailRead::Busy);
    return value.block;
}
void NoBlock() { assert(InputMask() == block::part::Select); }
void AllBlock() { assert((InputMask() & block::group::Everything) == block::group::Everything); }
void Hide() {
    assert(owner);
    lease_state.stage = ui::LeaseStage::Hidden;
    lease_state.requested = lease_state.hidden = true;
    lease_state.restored = lease_state.drained = false;
}
void Restore() {
    assert(!owner);
    lease_state = {};
    Frame();
    NoBlock();
}
void Start() {
    const auto n = search_starts;
    assert(run() == menu::Result::Ok);
    Frame();
    assert(owner && search_starts == n);
    AllBlock();
    Hide(); Frame();
    assert(search_starts == n + 1 && status == search::Status::Searching);
    AllBlock();
}
void FinishCancel() {
    for (unsigned i = 0; i < 4 && owner; ++i) Frame();
    assert(!owner);
    Restore();
}
void SetResults() {
    assert(size <= data.size());
    status = search::Status::Ready;
}
}

namespace gohan::game {
BottomScreenSnapshot ReadBottomScreen() { return bottom; }
InputSnapshot ReadInputSnapshot() { return {.buttons = input_buttons}; }
bool InputControllerReady() { return input_ready; }
void BottomScreenWait(unsigned) { ++wait_calls; } // 終了時にはフレームが進まない状態を再現
}
namespace gohan::ui::bottom_screen_lease {
LeaseStatus Status() { return lease_state; }
bool AcquireExclusive(std::uint32_t bit) {
    assert(bit == (1u << 11));
    if (owner || !lease_state.restored || !lease_state.drained || deny_acquire) return false;
    owner = true;
    lease_state.requested = true; lease_state.restored = lease_state.drained = false;
    lease_state.stage = LeaseStage::Exiting;
    return true;
}
bool ReleaseExclusive(std::uint32_t bit) {
    assert(bit == (1u << 11));
    if (deny_release) return false;
    assert(!list_busy); // 純正一覧が生きている間は返さない
    if (!owner) return true;
    owner = false; lease_state.hidden = lease_state.requested = false;
    lease_state.restoring = true; lease_state.stage = LeaseStage::Restoring;
    return true;
}
}
namespace gohan::features::island_sessions::player_search {
bool Start() {
    assert(!owner && !list_busy && !module_owned && !connect_owned && search::Drained() && !join::Busy());
    assert(friend_busy && lease_state.restored && !lease_state.requested);
    NoBlock();
    ++verify_starts;
    verify_cancelled=false;
    verify_busy=verify_allowed;
    return verify_busy;
}
void Step() {
    assert(verify_busy);
    ++verify_steps;
    if (verify_cancelled) verify_busy=false;
}
void Cancel() { verify_cancelled=true; }
bool Busy() { return verify_busy; }
std::uint32_t ExpectedSession() { return verify_expected; }
void StopForExit() { ++verify_exits; }
void Shutdown() { ++verify_shutdowns; verify_busy=false; }
}
#ifdef GOHAN_DEV
namespace gohan::game::island_test_observe {
void Step(std::uint32_t expected) { observed_expected=expected; }
}
#endif
namespace gohan::game::island_sessions {
std::uint32_t Milliseconds() { return clock_ms; }
}
namespace gohan::game::best_friend {
void SetIslandBusy(bool busy) { friend_busy = busy; }
}
namespace gohan::game::island_search {
bool Wire() { search_wired = wire_search; return search_wired; }
Entry simulated=Entry::Ready;
Entry CheckEntry() { return CanStart() ? simulated : Entry::Multiplayer; }
bool CanStart() { return search_wired && network && !native_pending; }
bool Available() { return CanStart() && connected; }
bool ConnectedForList() { return search_wired && network && connected; }
bool Refresh() {
    assert(owner && refreshing && (status==Status::Ready || status==Status::Empty));
    if (reject_refresh || !Available()) return false;
    ++refresh_starts; status=Status::Searching; size=0;
    return true;
}
bool CloseConnection() {
    if (!connect_owned) return true;
    if (native_pending) return false;
    connect_owned=false; connected=false; ++net_closes; return true;
}
bool Start() {
    if (!CanStart()) return false;
    assert(owner && lease_state.hidden);
    AllBlock(); ++search_starts;
    if (!connected) { ++net_starts; connect_owned=true; status=Status::Connecting; }
    else status=Status::Searching;
    pending_polls=0;
    return true;
}
void Step() {
    ++search_steps;
    if (status==Status::Connecting) {
        if (connect_error) status=Status::Error;
        else if (connect_finish) { connected=true; status=Status::Searching; }
    }
    if (native_pending && (status == Status::Cancelled || status == Status::Error)) ++pending_polls;
    if (stall.load()) {
        entered.store(true);
        while (!release_stall.load()) std::this_thread::yield();
    }
}
bool Busy() { return (native_pending && pending_polls < 120) || status == Status::Connecting || status == Status::Searching; }
bool Drained() { return !native_pending && status!=Status::Connecting && status!=Status::Searching; }
Status State() { return status; }
unsigned Limit() { return limit; }
std::span<const island_sessions::Session> Results() { return status==Status::Ready ? std::span<const island_sessions::Session>(data.data(), size) : std::span<const island_sessions::Session>(); }
void Cancel() { ++search_cancels; status = Status::Cancelled; size = 0; }
void StopForExit() { ++exit_signal; }
void Shutdown() { search_wired = false; ++search_shutdown; status = Status::Idle; }
}
namespace gohan::game::island_village_list {
bool Wire() { list_wired = wire_list; return list_wired; }
bool CanPrepare() { return list_wired && station; }
bool Available() { return CanPrepare() && (bottom.room==2 || module_owned); }
Preparation Prepare() {
    assert(owner && lease_state.hidden && connected && (search::State()==search::Status::Ready || search::State()==search::Status::Empty));
    ++prepare_calls;
    list_failure=Failure::None;
    if (!CanPrepare()) { list_failure=Failure::Scene; return Preparation::Error; }
    if (bottom.room!=2 && !module_owned) { ++module_starts; module_owned=true; }
    if (module_error) { list_failure=Failure::Matching; return Preparation::Error; }
    return module_wait ? Preparation::Waiting : Preparation::Ready;
}
bool ReleaseModule() {
    if (module_owned) {
        assert(!list_busy);
        if (deny_module_release) return false;
        ++module_closes; module_owned=false;
    }
    return true;
}
Failure LastFailure() { return list_failure; }
bool Start(std::span<const island_sessions::Session> rows) {
    list_failure=Failure::None;
    if (deny_list) {
        list_failure=partial_actor ? Failure::Install : Failure::Profile;
        if (partial_actor) { list_busy=true; list_close=false; }
        return false;
    }
    assert(owner && lease_state.hidden && !list_busy && rows.size() <= copy.size());
    AllBlock(); ++list_starts;
    copied = rows.size();
    for (std::size_t i = 0; i < rows.size(); ++i) copy[i] = rows[i];
    list_busy = true; list_close = false; list_accepting = false; confirmed = refreshing = false; choice=Choice::None;
    return true;
}
void Step() { ++list_steps; }
bool Busy() { return list_busy; }
bool AcceptingInput() { return list_busy && list_accepting && !list_close; }
Choice TakeChoice() {
    if (list_busy) return Choice::None;
    const auto result=choice; choice=Choice::None;
    return result;
}
bool BeginRefresh() {
    if (!AcceptingInput() || confirmed || refreshing || deny_refresh || choice!=Choice::None) return false;
    refreshing=true; return true;
}
bool FinishRefresh(std::span<const island_sessions::Session> rows) {
    assert(refreshing && list_busy);
    if (delay_finish) return false;
    copied=rows.size();
    for (std::size_t i=0; i<rows.size(); ++i) copy[i]=rows[i];
    refreshing=false; confirmed=false; ++refresh_finishes;
    return true;
}
void AbortRefresh() { refreshing=confirmed=false; }
bool Refreshing() { return refreshing; }
bool TakeConfirmed(island_sessions::Session &value) {
    if (!confirmed || refreshing) return false;
    value = confirmation; confirmed = false; list_close = true; return true;
}
void Cancel() { confirmed = refreshing = false; choice=Choice::None; if (list_busy) { ++list_cancels; list_close = true; } }
void StopForExit() { ++list_exit_signal; }
void Shutdown() { list_wired = false; list_busy = false; ++list_shutdown; }
}
namespace gohan::game::reaction_exit {
State Close(Session &) { return reaction; }
}
namespace gohan::game::island_join {
bool Wire() { join_wire = true; return true; }
bool Start(island_sessions::Session value) {
    assert(join_wire && !list_busy && owner && lease_state.hidden && bottom.screen_gone);
    AllBlock(); ++join_starts; join_target = value;
    if (!island_sessions::CanJoin(value)) return false;
    join_status = Status::Validating;
    return true;
}
bool StartNew() {
    assert(join_wire && !list_busy && owner && lease_state.hidden && bottom.screen_gone);
    AllBlock(); ++new_starts;
    join_status=Status::Armed;
    return true;
}
void Step() { ++join_steps; }
bool Busy() { return join_status == Status::Validating || join_status == Status::Armed; }
Status State() { return join_status; }
void Cancel() { ++join_cancels; join_status = Status::Cancelled; }
void StopForExit() { ++join_exits; }
void Shutdown() { join_wire = false; ++join_shutdown; join_status = Status::Idle; }
}
namespace gohan::menu {
bool PostText(const char *, const char *text, bool) { message = text; return true; }
}

int main(int argc, char **argv) {
    // 表示は公開ID・人数・受付だけ。0や全ビットも8桁大文字のまま。
    using types::Reception;
    auto text = types::Format({0x002b, 2, 4, Reception::Open});
    assert(std::u16string_view(text.id.data()) == u"0000002B");
    assert(std::u16string_view(text.population.data()) == u"2/4");
    assert(std::u16string_view(text.reception.data()) == u"受付中");
    text = types::Format({0xffffffffu, 255, 255, Reception::Closed});
    assert(std::u16string_view(text.id.data()) == u"FFFFFFFF");
    assert(std::u16string_view(text.population.data()) == u"255/255");
    assert(std::u16string_view(text.reception.data()) == u"不可");
    text = types::Format({0, 0, 0, Reception::Unknown});
    assert(std::u16string_view(text.id.data()) == u"00000000");
    assert(std::u16string_view(text.population.data()) == u"0/?" && std::u16string_view(text.reception.data()) == u"不明");

    const auto &feature = features::island_sessions::Feature();
    const auto binding = features::island_sessions::Bindings();
    assert(binding.size() == 1 && binding[0].item == menu::u16(menu::MenuId::GameIslandSessions));
    assert(binding[0].behavior == menu::Behavior::Trigger);
    run = binding[0].trigger.run; assert(run);
    bottom.room = 2; bottom.available = bottom.field_ready = bottom.screen_gone = true;
    wire_list = false; assert(feature.Wire());
    assert(search_shutdown == 1 && !search_wired && run() == menu::Result::Unsupported);
    wire_list = true; assert(feature.Wire());
    if (argc > 1 && std::string_view(argv[1]) == "refresh") {
        const types::Session a{0x12345678, 2, 4, Reception::Open};
        const types::Session b{0x87654321, 1, 4, Reception::Open};
        // 32bitの時計の周回を挟んで5秒。初回は空の一覧も表示する。
        clock_ms=0xfffff000u;
        Start(); assert(friend_busy); size=0; status=search::Status::Empty; Frame(); Frame();
        assert(list_busy && copied==0 && owner);
        list_accepting=true; Frame();
        clock_ms+=4999; Frame(); assert(refresh_starts==0);
        deny_refresh=true; ++clock_ms; Frame(); assert(refresh_starts==0);
        deny_refresh=false; Frame(); assert(refreshing && refresh_starts==1 && status==search::Status::Searching);
        clock_ms+=10000; Frame(); assert(refresh_starts==1 && copied==0 && !join_starts);
        size=1; data[0]=a; SetResults(); delay_finish=true; Frame();
        assert(refreshing && copied==0 && refresh_finishes==0);
        delay_finish=false; Frame(); assert(!refreshing && copied==1 && copy[0].id==a.id && refresh_finishes==1);
        Frame(); assert(refresh_starts==1);
        clock_ms+=5000; Frame(); assert(refresh_starts==2 && refreshing);
        // 古い行に対する確定が遅れて届いても処理しない。
        confirmation=a; confirmed=true; Frame(); assert(!join_starts);
        size=1; data[0]=b; SetResults(); Frame(); Frame();
        assert(!refreshing && copied==1 && copy[0].id==b.id && !join_starts);
        clock_ms+=5000; Frame(); assert(refresh_starts==3);
        input_buttons=block::part::B; Frame(); input_buttons=0;
        assert(list_close && status==search::Status::Cancelled && !refreshing && owner && friend_busy);
        list_busy=false; FinishCancel(); Frame(); assert(!friend_busy);
        // 検索要求が始まらなければ、同じ接続と旧結果を保持し、次の間隔で再試行。
        Start(); size=1; data[0]=a; SetResults(); Frame(); Frame(); list_accepting=true;
        clock_ms+=5000; reject_refresh=true; Frame(); reject_refresh=false;
        assert(!list_close && owner && friend_busy && !refreshing && copied==1 && copy[0].id==a.id);
        const auto before_retry=refresh_starts;
        clock_ms+=4999; Frame(); assert(refresh_starts==before_retry);
        ++clock_ms; Frame(); assert(refreshing && refresh_starts==before_retry+1);
        // 一度開始した検索の失敗は旧結果を無効化するので、安全に退場。
        status=search::Status::Error; Frame(); assert(list_close && owner && !refreshing);
        list_busy=false; FinishCancel(); Frame(); assert(!friend_busy);
        // 借りた接続の取消時は画面が復帰しても純正jobの実排出までフレンド再接続を抑える。
        Start(); native_pending=true; assert(run()==menu::Result::Ok); Frame(); FinishCancel();
        for (unsigned i=0;i<130;++i) Frame();
        assert(!owner && friend_busy && !search::Busy() && !search::Drained());
        native_pending=false; Frame(); assert(!friend_busy);
        // 検証検索への受け渡し。旧接続/一覧/画面を返すまでは一切開始しない。
        Start(); size=1; data[0]=a; SetResults(); Frame(); Frame(); list_accepting=true;
        const auto browse_count=search_starts, before_new=new_starts, before_join=join_starts;
        choice=list::Choice::Search; list_busy=false; Frame();
        assert(owner && !verify_starts && status==search::Status::Cancelled);
        AllBlock(); Frame(); assert(!owner && !verify_starts);
        Restore();
        assert(verify_busy && verify_starts==1 && friend_busy && !owner &&
               search_starts==browse_count && new_starts==before_new && join_starts==before_join);
        const auto before_steps=verify_steps, old_search_steps=search_steps, old_list_steps=list_steps;
        verify_expected=0xFEDCBA98;
        bottom.room=0x68; Frame();
#ifdef GOHAN_DEV
        assert(observed_expected==verify_expected);
#endif
        assert(verify_steps==before_steps+1 && search_steps==old_search_steps && list_steps==old_list_steps);
        assert(run()==menu::Result::Ok); Frame(); assert(!verify_busy && verify_cancelled);
        Frame(); assert(!friend_busy);
        bottom.room=2;
        // 返却途中のB取消では検証入力にならない。
        Start(); size=1; data[0]=a; SetResults(); Frame(); Frame();
        choice=list::Choice::Search; list_busy=false; Frame();
        input_buttons=block::part::B; Frame(); input_buttons=0;
        FinishCancel(); Frame(); assert(verify_starts==1 && !friend_busy);
        // 一時的な入力開始拒否は通信をせず短時間だけ再確認。
        Start(); size=1; data[0]=a; SetResults(); Frame(); Frame();
        choice=list::Choice::Search; list_busy=false; Frame(); Frame();
        verify_allowed=false; Restore();
        assert(verify_starts==2 && !verify_busy && friend_busy);
        verify_allowed=true;
        for (unsigned i=0;i<16;++i) Frame();
        assert(verify_starts==3 && verify_busy && friend_busy);
        assert(run()==menu::Result::Ok); Frame(); Frame(); assert(!friend_busy);
        // 恒久的な入力拒否では有限回の後に通常へ戻す。
        Start(); size=1; data[0]=a; SetResults(); Frame(); Frame();
        choice=list::Choice::Search; list_busy=false; Frame(); Frame();
        verify_allowed=false; Restore();
        for (unsigned i=0;i<140;++i) Frame();
        verify_allowed=true;
        assert(verify_starts==11 && !verify_busy && !friend_busy);
        // 空の一覧から新規を明示選択。旧行の参加とは分離し純正の退場を待つ。
        Start(); size=0; status=search::Status::Empty; Frame(); Frame();
        list_accepting=true; choice=list::Choice::New; Frame(); assert(!new_starts);
        list_busy=false; Frame(); assert(!new_starts && owner); Frame();
        assert(new_starts==1 && !join_starts && join_status==join::Status::Armed && friend_busy);
        Frame(); assert(!owner); Restore(); assert(friend_busy);
        assert(message.find("新しい島を作成しています")!=std::string::npos);
        assert(run()==menu::Result::Ok); Frame(); Frame(); NoBlock(); Frame(); assert(!friend_busy);
        feature.Shutdown(); assert(verify_shutdowns==1);
        std::puts("island refresh, verification handoff and new entry: monotonic interval, empty, deferred replace, stale, cancel, new reservation and friend gate OK");
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "joining") {
        const types::Session a{0x12345678, 2, 4, Reception::Open};
        const types::Session b{0x000000ff, 1, 4, Reception::Open};
        const types::Session full{0xabcafede, 4, 4, Reception::Open};
        assert(types::CanJoin(a) && !types::CanJoin(full));
        assert(!types::CanJoin({0, 1, 4, Reception::Open}) &&
               !types::CanJoin({1, 0, 4, Reception::Open}) &&
               !types::CanJoin({1, 1, 5, Reception::Open}) &&
               !types::CanJoin({1, 1, 4, Reception::Closed}) &&
               !types::CanJoin({1, 1, 4, Reception::Unknown}));
        const auto view = [&] {
            Start(); size = 3; data[0] = a; data[1] = b; data[2] = full;
            SetResults(); Frame(); Frame();
            assert(list_busy && owner);
            list_accepting = true; Frame(); NoBlock();
        };
        const auto confirm = [&](types::Session row) {
            confirmed = true; confirmation = row; Frame();
            AllBlock();
        };
        // 一覧の操作や詳細取消だけでは参加を開始しない。
        view(); Frame(); Frame(); assert(!join_starts);
        list_busy = false; Frame(); FinishCancel(); assert(!join_starts);
        // 一覧にないID、満員、通信失効時の選択を拒む。
        view(); confirm({999, 1, 4, Reception::Open});
        list_busy = false; FinishCancel(); assert(!join_starts);
        view(); confirm(full); list_busy = false; FinishCancel(); assert(!join_starts);
        view(); network = false; confirm(a); network = true;
        list_busy = false; FinishCancel(); assert(!join_starts);
        // 一覧退場を待つ。貸出中でタブがまだ戻らなくても再確認できる。
        view(); confirm(b); Frame(); assert(!join_starts);
        bottom.field_ready = false;
        list_busy = false; bottom.screen_gone = false; Frame(); assert(!join_starts);
        bottom.screen_gone = true; Frame();
        assert(join_starts == 1 && join_target.id == b.id && join_status == join::Status::Validating);
        AllBlock(); Frame(); assert(join_starts == 1 && owner);
        bottom.field_ready = true;
        // Bによる再確認中止。新規操作が可能になるまで画面復帰を待つ。
        input_buttons = block::part::B; Frame(); input_buttons = 0;
        assert(join_cancels == 1); FinishCancel();
        // 受付再確認するが、満員/消滅時は港への予約を残さない。
        view(); confirm(a); list_busy = false; Frame();
        assert(join_starts == 2);
        join_status = join::Status::Unavailable; Frame(); FinishCancel(); assert(join_cancels == 2);
        // 屋内で決めても Armed になり、貸出復帰とモジュール返却の後に港へ行ける。
        bottom.room=0x43; view(); confirm(b); list_busy = false; Frame();
        join_status = join::Status::Armed; Frame();
        assert(!owner && lease_state.restoring); AllBlock();
        Restore();
        assert(message.find("移動") != std::string::npos);
        bottom.room = 0; Frame(); NoBlock();
        assert(join_status == join::Status::Armed && join_cancels == 2);
        assert(run() == menu::Result::Ok); Frame(); Frame(); NoBlock();
        assert(join_cancels == 3 && join_status == join::Status::Cancelled);
        bottom.room = 2;
        // 純正出発で受理された選択だけ、一度で終了。別の島や再実行を発生させない。
        view(); confirm(a); list_busy = false; Frame();
        join_status = join::Status::Armed; Frame(); Restore();
        bottom.room = 0; join_status = join::Status::Started; Frame();
        assert(join_starts == 4 && join_target.id == a.id && join_cancels == 3);
        NoBlock(); Frame(); assert(join_starts == 4);
        bottom.room = 2;
        // 退場後に確認が公開される実際の境界。Busy=falseより先に決定を取得する。
        view(); list_busy = false; confirm(b); Frame();
        assert(join_starts == 5 && join_target.id == b.id);
        join_status = join::Status::Unavailable; Frame(); FinishCancel();
        // 予約中プラグイン終了の合図とフレーム停止時の後始末。
        view(); confirm(b); list_busy = false; Frame();
        join_status = join::Status::Armed; Frame(); Restore();
        features::island_sessions::StopForExit();
        assert(join_exits == 1 && !wait_calls);
        feature.Shutdown(); assert(join_shutdown == 1 && !join_wire && !owner);
        NoBlock();
        std::puts("island session ticket entry: explicit confirmation, stale/full rejection, native return, revalidation, armed/exit OK");
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "shutdown") {
        Start(); size = 1; SetResults(); Frame(); Frame();
        assert(list_busy && owner);
        feature.Shutdown(); // ゲームフレームなし。上限後に接続・貸出・入力所有を返す。
        assert(wait_calls == 180 && !owner && !list_busy && search_shutdown == 2 && list_shutdown == 1);
        NoBlock(); Frame(); assert(run() == menu::Result::Unsupported);
        std::puts("island sessions entry: normal shutdown without frames OK");
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "stalled") {
        Start(); stall.store(true);
        std::thread active(Frame);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!entered.load() && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
        assert(entered.load());
        features::island_sessions::StopForExit(); assert(!wait_calls);
        assert(run() == menu::Result::Unsupported);
        feature.Shutdown(); // 実行中の接続と枠を同時に破壊しない。待つ上限だけを使う。
        assert(wait_calls == 32 && search_shutdown == 1 && list_shutdown == 0 && owner);
        release_stall.store(true); active.join();
        feature.Shutdown(); // 排出完了後なら再試行で片付けられる。
        assert(!owner && search_shutdown == 2 && list_shutdown == 1);
        NoBlock();
        std::puts("island sessions entry: stalled callback bounded refusal and retry OK");
        return 0;
    }
    for (unsigned i = 0; i < 12; ++i) Frame();
    assert(!owner && !search_starts && !list_starts && !search_steps && !list_steps);
    NoBlock();

    station = false; assert(run() == menu::Result::Told); station = true;
    input_ready = false; assert(run() == menu::Result::Told); input_ready = true;
    network = false; assert(run() == menu::Result::Told); network = true;
    bottom.menu_open = true; assert(run() == menu::Result::Told); bottom.menu_open = false;
    lease_state.requested = true; assert(run() == menu::Result::Busy); lease_state.requested = false;
    assert(!owner && !search_starts && !list_starts);

    // 準備待ち中は画面や通信を取らず、Bで中止できる。待ち続けた場合も理由を示す。
    search::simulated=search::Entry::Field;
    assert(run()==menu::Result::Ok); Frame();
    input_buttons=block::part::B; Frame(); input_buttons=0; FinishCancel();
    assert(!owner && !search_starts && message=="中止しました");
    assert(run()==menu::Result::Ok);
    for (unsigned i=0;i<605;++i) Frame();
    assert(!owner && !search_starts && message=="セーブ中か画面の切り替え中です");
    search::simulated=search::Entry::Ready;

    search::simulated=search::Entry::FriendLogin;
    assert(run()==menu::Result::Ok); Frame();
    input_buttons=block::part::B; Frame(); input_buttons=0; FinishCancel();
    assert(!owner && !search_starts && message=="中止しました");
    search::simulated=search::Entry::Ready;

    // 屋外・屋内とも、先に自分で開始した接続が成功するまで検索一覧を開かない。
    for (const unsigned location : {0u, 0x43u}) {
        bottom.room=location; connected=false; connect_finish=false;
        reaction=game::reaction_exit::State::Waiting;
        search::simulated=search::Entry::FriendLogin;
        assert(run()==menu::Result::Ok); Frame(); assert(!owner);
        for (unsigned i=0;i<1900;++i) Frame();
        assert(!owner && !connect_owned && message.find("本体のフレンド")!=std::string::npos);
        search::simulated=search::Entry::Service;
        for (unsigned i=0;i<8;++i) Frame();
        assert(!owner && !connect_owned);
        search::simulated=search::Entry::Ready;
        Frame(); assert(!owner);
        reaction=game::reaction_exit::State::Clear; Frame(); Hide(); Frame();
        assert(status==search::Status::Connecting && !list_busy);
        const auto calls=prepare_calls;
        for (unsigned i=0;i<5;++i) Frame();
        assert(status==search::Status::Connecting && !module_owned && prepare_calls==calls);
        connect_finish=true; Frame(); assert(status==search::Status::Searching);
        size=1; data[0]={0xabcd1234u, 1, 4, Reception::Open}; SetResults(); Frame(); module_wait=true; Frame(); Frame();
        assert(module_owned && !list_busy && size==1 && status==search::Status::Ready);
        const auto searches=search_starts;
        module_wait=false; Frame(); assert(list_busy && copied==1 && copy[0].id==0xabcd1234u && search_starts==searches);
        list_busy=false; Frame(); FinishCancel();
        assert(!connected && !connect_owned && !module_owned && net_starts==net_closes);
    }
    // 接続失敗、接続中のB、モジュール失敗でも元の画面と通信を返す。
    bottom.room=0; connected=false; connect_finish=false; connect_error=true;
    assert(run()==menu::Result::Ok); Frame(); Hide(); Frame(); Frame(); FinishCancel();
    assert(!connect_owned && !connected && !list_busy);
    assert(message=="インターネットに接続できませんでした");
    connect_error=false; assert(run()==menu::Result::Ok); Frame(); Hide(); Frame();
    Frame(); input_buttons=block::part::B; Frame(); input_buttons=0; FinishCancel();
    assert(!connect_owned && net_starts==net_closes);
    connected=true; module_error=true; Start(); size=1; SetResults(); Frame(); Frame(); FinishCancel();
    module_error=false; assert(connected && !module_owned && module_starts==module_closes);
    assert(message=="一覧: 駅の通信準備に失敗");
#ifdef GOHAN_DEV
    const auto &failure=features::island_sessions::island_entry_failure;
    assert(failure.phase==4 && failure.reason==3 && failure.search_state==static_cast<unsigned>(search::Status::Ready) &&
           failure.list_reason==static_cast<unsigned>(list::Failure::Matching) && failure.rows==1 && failure.room==0 && failure.flags==3);
#endif
    // Startが部分生成後失敗しても、純正actorを先に閉じてから借りたモジュールを返す。
    deny_list=true; partial_actor=true;
    Start(); size=1; SetResults(); Frame(); Frame();
    assert(list_busy && owner && module_owned && list_close && message=="一覧: 画面の設定に失敗");
    Frame(); assert(list_busy && owner && module_owned); AllBlock();
    list_busy=false; FinishCancel();
    deny_list=false; partial_actor=false;
    assert(!owner && !module_owned && connected);
#ifdef GOHAN_DEV
    assert(failure.phase==4 && failure.reason==4 && failure.list_reason==static_cast<unsigned>(list::Failure::Install) && failure.flags==7);
#endif
    // 読み込み待ちの取消と、返却が遅い時の再実行拒否。入力は有限待ち後に戻る。
    Start(); size=1; SetResults(); Frame(); module_wait=true; Frame();
    assert(module_owned && !list_busy);
    deny_module_release=true;
    assert(run()==menu::Result::Ok); Frame(); assert(!owner);
    Restore();
    for (unsigned i=0;i<181;++i) Frame();
    NoBlock(); assert(module_owned && run()==menu::Result::Busy);
    deny_module_release=false; module_wait=false; Frame();
    assert(!module_owned && module_starts==module_closes);
    Start(); size=1; SetResults(); Frame(); Frame(); assert(list_busy && owner);
    list_busy=false; Frame(); FinishCancel();
#ifdef GOHAN_DEV
    // 取消、復帰、正常な再実行は直前の失敗証跡を消さない。
    assert(failure.phase==4 && failure.reason==4 && failure.list_reason==static_cast<unsigned>(list::Failure::Install));
#endif
    // Start成功後に異常で純正actorを失った時も、通常取消と区別する。
    Start(); size=1; SetResults(); Frame(); Frame(); assert(list_busy && owner);
    list_failure=list::Failure::Actor; list_busy=false; Frame(); FinishCancel();
    assert(message=="一覧: 画面生成に失敗");
#ifdef GOHAN_DEV
    assert(failure.phase==5 && failure.reason==4 && failure.list_reason==static_cast<unsigned>(list::Failure::Actor));
#endif
    bottom.room=2; search_starts=list_starts=search_steps=list_steps=search_cancels=list_cancels=0;
    // メニューにいる間は通信しない。再実行で予約を取り消す。押しっぱなしも次の操作にならない。
    Menu(true); assert(run() == menu::Result::Ok);
    for (unsigned i = 0; i < 3; ++i) Frame();
    assert(!owner && !search_starts);
    assert(run() == menu::Result::Ok); Frame(); Frame(); Frame(); NoBlock();
    assert(!owner && !search_starts);
    assert(run() == menu::Result::Ok);
    input_buttons = block::part::B; Menu(false); Frame(); Hide(); Frame();
    assert(search_starts == 1 && owner);
    Frame(); assert(status == search::Status::Searching);
    input_buttons = 0; Frame();
    input_buttons = block::part::B; Frame(); input_buttons = 0;
    assert(status == search::Status::Cancelled && !list_starts); FinishCancel();

    // 排他貸出の競合、検索開始時に通信が失効、待ちの上限。
    deny_acquire = true; assert(run() == menu::Result::Ok); Frame(); Frame(); Frame(); NoBlock();
    deny_acquire = false; assert(!owner && search_starts == 1);
    assert(run() == menu::Result::Ok); Frame();
    network = false; Hide(); Frame(); network = true;
    FinishCancel(); assert(search_starts == 1);
    assert(run() == menu::Result::Ok); Frame();
    for (unsigned i = 0; i <= 180; ++i) Frame();
    FinishCancel(); assert(search_starts == 1);

    // 0件でも新規と検索へ進める。通信失敗は一覧を出さない。
    Start(); size=0; status = search::Status::Empty; Frame(); Frame();
    assert(list_busy && copied==0); list_busy=false; Frame(); FinishCancel(); list_starts=0;
    Start(); status = search::Status::Error; Frame(); FinishCancel(); assert(!list_starts);
    Start(); size = data.size();
    for (std::size_t i = 0; i < size; ++i) data[i] = {std::uint32_t(i + 0x10000000u), 2, 4, Reception::Open};
    SetResults(); Frame(); Menu(true); Frame();
    assert(!list_starts && owner && size == data.size());
    Menu(false); Frame(); assert(list_starts == 1 && list_busy && copied == data.size());
    AllBlock(); // 入場中はゲームのプレイヤーを動かさず、一覧が入力を受け取れる所まで待つ
    Frame(); AllBlock();
    list_accepting = true; Frame(); NoBlock();
    assert(copy[0].id == 0x10000000u && copy.back().id == 0x10000011u);
    assert(run() == menu::Result::Ok); Frame();
    assert(list_close && list_busy && owner && list_cancels == 1); AllBlock();
    assert(run() == menu::Result::Busy);
    deny_release = true; list_busy = false; Frame(); assert(owner);
    deny_release = false; FinishCancel();

    // 純正のBで一覧を退場させた場合も、再入室操作ではなく返却だけ。
    Start(); size = 1; limit = 1; SetResults(); Frame(); Frame();
    assert(list_busy && list_starts == 2 && message.find("1件") != std::string::npos);
    limit = 18;
    list_busy = false; Frame(); FinishCancel();

    // 途中の駅移動、検索結果が来ても表示前に場面が変化、一覧要求失敗。
    Start(); ++bottom.room; Frame(); FinishCancel(); assert(list_starts == 2); bottom.room = 2;
    Start(); size = 1; SetResults(); Frame(); station = false; Frame(); station = true;
    FinishCancel(); assert(list_starts == 2);
    Start(); size = 1; SetResults(); Frame(); network = false; Frame(); network = true;
    FinishCancel(); assert(list_starts == 2);
    Start(); size = 1; SetResults(); Frame(); deny_list = true; Frame(); deny_list = false;
    FinishCancel(); assert(list_starts == 2 && message=="一覧: 画面の種類が違います");

    // 取消済み旧ジョブの排出前は、新たな接続を開始しない。
    Start(); native_pending = true; assert(run() == menu::Result::Ok); Frame(); FinishCancel();
    assert(run() == menu::Result::Busy); // 画面は戻るが純正ジョブの排出は終わっていない
    for (unsigned i = 0; i < 122; ++i) Frame();
    NoBlock(); assert(run() == menu::Result::Told); // 待ち表示は終わっても旧ジョブがある間は拒否
    native_pending = false;
    Start(); size = 1; SetResults(); Frame(); Frame(); assert(list_busy && owner);

    // 終了通知ではフレーム待ちなし。通常の終了で両接続と入力・貸出を返す。
    const auto steps = search_steps + list_steps;
    features::island_sessions::StopForExit(); Frame();
    assert(exit_signal == 1 && list_exit_signal == 1 && !wait_calls && search_steps + list_steps == steps);
    assert(run() == menu::Result::Unsupported);
    feature.Shutdown(); Frame();
    assert(!list_busy && !owner && !search_wired && !list_wired && search_shutdown == 2 && list_shutdown == 1);
    assert(!wait_calls);
    NoBlock();
    feature.Shutdown(); assert(search_shutdown == 2 && list_shutdown == 1);
    std::puts("island sessions entry: explicit trigger, cancel, native list lease, format and shutdown OK");
}

namespace gohan::game::island_join { bool DepartNow() { return true; } }
