#include "game/island_search.hpp"
#include "game/island_search_model.hpp"
#include "game/hook_batch.hpp"
#include "core/signal.hpp"
#include <3ds.h>
#include <cstring>
#include <limits>

extern "C" void gohan_island_search_callback();
namespace gohan::game::island_search {
namespace {
using namespace detail;
using Address = std::uintptr_t;
constexpr Address Dispatch = 0x00517014, NetInstance = 0x00A1C000, NetMgr = 0x0094D644;
constexpr Address SessionManager = 0x0096EA7C, IslandKind = 0x00513420;
constexpr Address ConnectedFriend = 0x00624D10, NetError = 0x007463E4;
constexpr Address Multiplayer = 0x002FC8BC, Room = 0x002F75CC;
constexpr Address InitPIA = 0x005114A4, MakeCriteria = 0x0040A8F0, SetMode = 0x00409F78;
constexpr Address SetMost = 0x0040A038, SetLeast = 0x0040A058, SetOpened = 0x00409FE4;
constexpr Address BeginBrowse = 0x0044A0FC, DoneBrowse = 0x00732F74, ResultBrowse = 0x00732EFC;
constexpr Address SessionList = 0x0044AD88, CancelJob = 0x004254C4;
constexpr Address NexMatchTable = 0x008F9530;
constexpr Address NexListTable = 0x008FAADC, NexInfoTable = 0x008F9230, BrowseJobTable = 0x008F98E4;
constexpr unsigned CriteriaBytes = 0xA18;
constexpr unsigned DrainFrames = 120;
constexpr unsigned TimeoutFrames = 1800; // メニューを待たせない。ネイティブの通信側の時間とは別。
Exchange exchange;
core::Signal wired;
core::ActivityCount active;
// 以下は game thread の値。開始時の通信所有と場面は依頼と共に公開。
Status status = Status::Idle;
unsigned elapsed = 0, drain_elapsed = 0, start_room = 0, start_mode = 0;
Address start_framework = 0, start_manager = 0;
// 上の開始時の値はRequestの公開前に書き、Running/Requested中は書き替えない。
// 以下の所有印はネット側だけで使う。純正のオブジェクトを保存・解放しない。
Address owned_manager = 0, owned_job = 0, owned_system = 0;
unsigned owned_mode = 0, owned_limit = 0;
bool cancel_sent = false;

template<class R, class... A> R Call(Address fn, A... a) { return reinterpret_cast<R(*)(A...)>(fn)(a...); }
// 他スレッドで共用するゲーム側メモリのキャッシュは使わない。
bool Readable(Address addr, std::size_t n) {
    if (!addr || !n || n - 1 > std::numeric_limits<Address>::max() - addr) return false;
    MemInfo m{};
    PageInfo p{};
    if (svcQueryMemory(&m, &p, addr) < 0 || m.state == MEMSTATE_FREE || !(m.perm & MEMPERM_READ)) return false;
    return addr >= m.base_addr && addr - m.base_addr < m.size && n <= m.size - (addr - m.base_addr);
}
template<class T> bool Read(Address at, T &out) {
    if (!Readable(at, sizeof out)) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(at), sizeof out);
    core::AcquireFence();
    return true;
}
template<class T> T At(Address at) { T v{}; Read(at, v); return v; }
bool Object(Address at, unsigned n) { return at >= 0x100000 && at < 0x40000000 && !(at & 3) && Readable(at, n); }
bool SameRoom(unsigned room) { return static_cast<unsigned>(Call<int>(Room)) == room; }
bool Connected(Address *framework = nullptr) {
    const Address mgr = At<Address>(NetMgr), fw = At<Address>(NetInstance + 0xB8);
    if (!Object(mgr, 0x132B1) || !Object(fw, 0x156)) return false;
    // 通常フィールド。通信の準備/接続/他のサービスとの交代中は利用しない。
    if (At<std::uint8_t>(mgr + 0x13266) != 6 || At<std::uint8_t>(mgr + 0x787D) != 8 ||
        At<std::uint8_t>(mgr + 0x1326F) > 1 ||
        (At<std::uint8_t>(fw + 0x144) && !At<std::uint8_t>(fw + 0x30))) return false;
    // 純正取得関数の読み先だけを同じ実体から検査する。途中でglobalを読み直す呼出は避ける。
    if (At<Address>(NetMgr) != mgr || At<Address>(NetInstance + 0xB8) != fw) return false;
    if (framework) *framework = fw;
    return true;
}
bool IdleDispatcher(Address system, Address &manager, Address &job) {
    Address fw = 0;
    if (!Connected(&fw) || !Object(system, 0x32C) || At<Address>(fw + 0x1C) != system ||
        At<std::uint8_t>(fw + 0x30) || At<Address>(system + 0x2B8) ||
        At<std::uint8_t>(system + 0x2BC) || At<std::uint8_t>(system + 0x2D0) != 6) return false;
    manager = At<Address>(SessionManager);
    if (!Object(manager, 0xC4) || At<std::uint8_t>(manager + 0x90) == 1) return false;
    job = At<Address>(manager + 0x18);
    return Object(job, 0x68) && At<Address>(job) == BrowseJobTable && !At<Address>(job + 0x40);
}
Address List(Address manager) {
    // AVの一覧取得はmanager内の選択欄と純正仮想表を辿る。実体の型も照合する。
    if (!Object(manager, 0xC4) || At<std::uint8_t>(manager + 0xB5) > 2) return 0;
    const auto entry = At<Address>(manager + 0xB8 + 4 * At<std::uint8_t>(manager + 0xB5));
    if (!Object(entry, 4)) return 0;
    const auto table = At<Address>(entry);
    if (table != NexMatchTable || At<Address>(table + 28) != 0x003FC8CC) return 0;
    const auto list = Call<Address>(SessionList, manager);
    return Object(list, 16) && At<Address>(list) == NexListTable ? list : 0;
}
bool Copy(Address manager, unsigned mode, unsigned limit, Snapshot &out) {
    const auto list = List(manager);
    if (!list || At<unsigned>(list + 8) != limit) return false;
    unsigned n = At<unsigned>(list + 4);
    const auto array = At<Address>(list + 12);
    if (n > limit || (n && !Object(array, 4 * n))) return false;
    out.capacity = limit;
    for (unsigned i = 0; i < n; ++i) {
        const auto info = At<Address>(array + 4 * i);
        if (!Object(info, 0x19) || At<Address>(info) != NexInfoTable) return false;
        out.Add({At<unsigned>(info + 4), At<unsigned>(info + 8), At<unsigned>(info + 0xC),
                 At<unsigned>(info + 0x10), At<unsigned>(info + 0x14), At<std::uint8_t>(info + 0x18)}, mode);
    }
    return true;
}
void Finish(bool ok, const Snapshot &out = {}) {
    owned_manager = owned_job = owned_system = 0;
    owned_mode = owned_limit = 0;
    cancel_sent = false;
    exchange.Finish(ok, out);
}
bool OwnStill() {
    return owned_manager && At<Address>(SessionManager) == owned_manager && Object(owned_manager, 0xC4) &&
        At<Address>(owned_manager + 0x18) == owned_job && Object(owned_job, 0x68) &&
        At<Address>(owned_job) == BrowseJobTable && At<std::uint8_t>(owned_manager + 0xA4) == 2;
}
void CancelOwn() {
    // 純正 browse job がこの操作の結果欄を保持する時だけ、同じ取消処理を使う。
    if (!cancel_sent && OwnStill() && At<Address>(owned_job + 0x40) == owned_manager + 0x90 &&
        At<std::uint8_t>(owned_manager + 0x90) == 1 && !At<Address>(owned_manager + 0x98)) {
        Call<void>(CancelJob, owned_manager + 0x90);
        cancel_sent = true;
    }
}
void Begin(Address system) {
    if (exchange.Cancelled()) { Finish(false); return; }
    Address mgr = 0, job = 0;
    if (!SameRoom(start_room) || !IdleDispatcher(system, mgr, job) ||
        At<Address>(NetInstance + 0xB8) != start_framework || mgr != start_manager) {
        Finish(false); return;
    }
    const unsigned mode = At<unsigned>(IslandKind);
    const auto list = List(mgr);
    const unsigned capacity = list ? At<unsigned>(list + 8) : 0u;
    if (mode != start_mode || !IslandMode(mode) || !ListLimit(capacity)) { Finish(false); return; }
    // 純正同期検索の入口が用いるPIA検索層の準備だけ。フレンド通信を開き直さない。
    if (!At<std::uint8_t>(system + 0xC + 0x69)) {
        alignas(8) std::uint8_t settings[40]{};
        std::uint32_t word = 10000;
        std::memcpy(settings + 12, &word, 4);
        word = 1000; std::memcpy(settings + 16, &word, 4);
        word = 0xFFFFFFFF; std::memcpy(settings + 20, &word, 4);
        word = 1000; std::memcpy(settings + 28, &word, 4);
        settings[0] = 1;
        if (Call<int>(InitPIA, system + 0xC, settings) < 0) { Finish(false); return; }
    }
    if (exchange.Cancelled() || At<Address>(SessionManager) != mgr || At<std::uint8_t>(mgr + 0x70) != 1 ||
        At<Address>(job + 0x40)) { Finish(false); return; }
    // 純正ジョブは条件から自身の検索リストを組み立てる。後の通信処理にはこのスタックを渡さない。
    alignas(8) std::uint8_t criteria[CriteriaBytes]{};
    const auto rules = reinterpret_cast<Address>(criteria);
    Call<void>(MakeCriteria, rules);
    criteria[4] = 2;
    std::memcpy(criteria + 12, &capacity, 4);
    Call<void>(SetMode, rules, mode);
    Call<void>(SetLeast, rules, 1u);
    Call<void>(SetMost, rules, 4u);
    Call<void>(SetOpened, rules, 1u);
    if (exchange.Cancelled() || At<Address>(system + 0x2B8) ||
        Call<int>(BeginBrowse, mgr, rules) < 0) { Finish(false); return; }
    owned_manager = mgr; owned_job = job; owned_system = system;
    owned_mode = mode; owned_limit = capacity;
}
void Poll(Address system) {
    if (!OwnStill() || system != owned_system) { Finish(false); return; }
    Address fw = 0;
    const bool same = Connected(&fw) && At<Address>(fw + 0x1C) == system &&
        SameRoom(start_room) && fw == start_framework &&
        !At<Address>(system + 0x2B8) && !At<std::uint8_t>(fw + 0x30) &&
        At<unsigned>(IslandKind) == owned_mode;
    if (!same) exchange.Cancel();
    if (exchange.Cancelled()) CancelOwn();
    if (At<Address>(owned_job + 0x40)) return; // ゲームのジョブの排出を待つ。ここで待機はしない。
    if (exchange.Cancelled()) { Finish(false); return; }
    if (!Call<bool>(DoneBrowse, owned_manager) || Call<int>(ResultBrowse, owned_manager) < 0) {
        Finish(false); return;
    }
    Snapshot out;
    const bool ok = Copy(owned_manager, owned_mode, owned_limit, out);
    Finish(ok, out);
}
const CodeCheck checks[] = {
    {BeginBrowse,32,0xC6D1DAC5}, {InitPIA,32,0xC832D2CC}, {MakeCriteria,32,0x7BF01A36},
    {SetMode,32,0x5D220D61}, {SetMost,32,0x3EDA8C73}, {SetLeast,32,0x3E19B0DD},
    {SetOpened,32,0x931A69CC}, {DoneBrowse,32,0x3A8D6F92}, {ResultBrowse,32,0xDB77D86C},
    {SessionList,32,0xD1D5AE56}, {CancelJob,32,0x7363BAF8}, {ConnectedFriend,32,0xE730C789},
    {NetError,32,0x6B10F69B}, {Multiplayer,32,0xA9BCCFFA}, {Room,32,0xD9B97DB2},
    {0x0040B32C,32,0x59400DFE}, {0x003F940C,32,0xFCB97EE2}
};
const HookSpec hooks[] = {{{Dispatch,32,0xF1B8B16E}, reinterpret_cast<Address>(&gohan_island_search_callback), HookKind::Hook}};
HookBatch batch(NativeHookBackend(), hooks);
}
extern "C" void gohan_island_search_dispatch(Address system) {
    active.Enter();
    if (!exchange.Stopped()) {
        if (exchange.Claim()) Begin(system);
        else if (exchange.State() == Phase::Running) Poll(system);
    } else if (exchange.State() == Phase::Running) CancelOwn();
    active.Leave();
}
bool Wire() {
    if (wired.Get()) return true;
    wired.Set(VerifyNative(checks) && batch.Wire() == Result::Ok);
    return wired.Get();
}
bool Available() {
    Address fw = 0;
    return wired.Get() && !exchange.Stopped() && !exchange.Pending() && SameRoom(2) && IslandMode(At<unsigned>(IslandKind)) && Connected(&fw) &&
        !At<std::uint8_t>(fw + 0x30);
}
bool Start() {
    if (!Available()) return false;
    start_room = static_cast<unsigned>(Call<int>(Room));
    start_mode = At<unsigned>(IslandKind);
    if (start_room != 2 || !IslandMode(start_mode) || !Connected(&start_framework)) return false;
    start_manager = At<Address>(SessionManager);
    if (!Object(start_manager, 0xC4)) return false;
    if (!exchange.Request()) return false;
    status = Status::Searching; elapsed = drain_elapsed = 0;
    return true;
}
void Step() {
    if (status == Status::Error || status == Status::Cancelled) {
        if (exchange.Pending() && drain_elapsed < DrainFrames) ++drain_elapsed;
        return;
    }
    if (status != Status::Connecting && status != Status::Searching && status != Status::Ready &&
        status != Status::Empty) return;
    Address fw = 0;
    if (!Connected(&fw) || fw != start_framework || At<Address>(SessionManager) != start_manager ||
        !SameRoom(start_room) || At<unsigned>(IslandKind) != start_mode ||
        At<std::uint8_t>(fw + 0x30)) {
        exchange.Cancel(); status = Status::Error; return;
    }
    if (status == Status::Ready || status == Status::Empty) return;
    if (++elapsed >= TimeoutFrames) { exchange.Cancel(); status = Status::Error; return; }
    const auto phase = exchange.State();
    if (phase == Phase::Ready) status = exchange.Value().count ? Status::Ready : Status::Empty;
    else if (phase == Phase::Failed) status = Status::Error;
}
void Cancel() {
    exchange.Cancel();
    if (status != Status::Cancelled && status != Status::Error) drain_elapsed = 0;
    status = Status::Cancelled;
}
bool Busy() {
    if (exchange.Stopped()) return false;
    if (status == Status::Connecting || status == Status::Searching) return true;
    // 画面を戻す待ちは有限。nativeの排出が遅れてもAvailableは拒否する。
    return exchange.Pending() && drain_elapsed < DrainFrames;
}
Status State() { return exchange.Stopped() ? Status::Cancelled : status; }
std::span<const island_sessions::Session> Results() {
    Address fw = 0;
    if (State() != Status::Ready || exchange.State() != Phase::Ready || !SameRoom(start_room) ||
        !Connected(&fw) || fw != start_framework || At<Address>(SessionManager) != start_manager ||
        At<unsigned>(IslandKind) != start_mode || At<std::uint8_t>(fw + 0x30)) return {};
    const auto &value = exchange.Value(); return {value.rows.data(), value.count};
}
unsigned Limit() {
    return (State() == Status::Ready || State() == Status::Empty) && exchange.State() == Phase::Ready
        ? exchange.Value().capacity : 0;
}
void StopForExit() { exchange.Stop(); }
void Shutdown() {
    StopForExit();
    // 通信結果を待つ必要はない。短いフック処理の境界だけ待って、停止中に取り下げる。
    for (unsigned i = 0; i < 100; ++i) {
        {
            PausedGame pause;
            if (!active.Get()) {
                // 停止中、所有nativeジョブと取消欄が一致・callback無しの場合だけ純正の取消印を立てる。
                // CancelJob は結果整数と状態4の2ストアのみ（callback欄が無い場合）。通信関数を待たない。
                CancelOwn(); batch.ShutdownStopped(); wired.Set(false); return;
            }
        }
        svcSleepThread(1000000);
    }
    // 実機で未知の停止状態でも無制限には待たない。新規処理は既に止めている。
    batch.Shutdown();
    wired.Set(false);
}
}
