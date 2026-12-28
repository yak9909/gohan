#include "features/island_sessions/island_sessions.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "game/bottom_screen.hpp"
#include "game/input_hook.hpp"
#include "game/island_search.hpp"
#include "game/island_village_list.hpp"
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
namespace types = game::island_sessions;
namespace lease = ui::bottom_screen_lease;
namespace block = core::input_block;

namespace {
game::BottomScreenSnapshot bottom;
ui::LeaseStatus lease_state;
bool wire_search = true, wire_list = true, network = true, station = true, input_ready = true;
bool native_pending = false, list_busy = false, list_close = false, list_accepting = false, deny_list = false;
bool search_wired = false, list_wired = false, owner = false;
bool deny_acquire = false, deny_release = false;
std::uint16_t input_buttons = 0;
search::Status status = search::Status::Idle;
std::array<types::Session, types::MaxSessions> data{}, copy{};
std::size_t size = 0, copied = 0;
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
namespace gohan::game::island_search {
bool Wire() { search_wired = wire_search; return search_wired; }
bool Available() { return search_wired && network && station && bottom.room == 2 && !native_pending; }
bool Start() {
    if (!Available()) return false;
    assert(owner && lease_state.hidden);
    AllBlock(); ++search_starts;
    status = Status::Searching; pending_polls = 0;
    return true;
}
void Step() {
    ++search_steps;
    if (native_pending && (status == Status::Cancelled || status == Status::Error)) ++pending_polls;
    if (stall.load()) {
        entered.store(true);
        while (!release_stall.load()) std::this_thread::yield();
    }
}
bool Busy() { return (native_pending && pending_polls < 120) || status == Status::Connecting || status == Status::Searching; }
Status State() { return status; }
unsigned Limit() { return limit; }
std::span<const island_sessions::Session> Results() { return {data.data(), size}; }
void Cancel() { ++search_cancels; status = Status::Cancelled; size = 0; }
void StopForExit() { ++exit_signal; }
void Shutdown() { search_wired = false; ++search_shutdown; status = Status::Idle; }
}
namespace gohan::game::island_village_list {
bool Wire() { list_wired = wire_list; return list_wired; }
bool Available() { return list_wired && station && bottom.room == 2; }
bool Start(std::span<const island_sessions::Session> rows) {
    if (deny_list) return false;
    assert(owner && lease_state.hidden && !list_busy && rows.size() <= copy.size());
    AllBlock(); ++list_starts;
    copied = rows.size();
    for (std::size_t i = 0; i < rows.size(); ++i) copy[i] = rows[i];
    list_busy = true; list_close = false; list_accepting = false;
    return true;
}
void Step() { ++list_steps; }
bool Busy() { return list_busy; }
bool AcceptingInput() { return list_busy && list_accepting && !list_close; }
void Cancel() { if (list_busy) { ++list_cancels; list_close = true; } }
void StopForExit() { ++list_exit_signal; }
void Shutdown() { list_wired = false; list_busy = false; ++list_shutdown; }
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

    // 0件、通信エラー、上限内の一覧。通常の検索結果を流用せず、表示中に再検索しない。
    Start(); status = search::Status::Empty; Frame(); FinishCancel(); assert(!list_starts);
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
    FinishCancel(); assert(list_starts == 2);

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
