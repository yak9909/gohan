#include "game/island_join.hpp"
#include "game/island_join_model.hpp"
#include "game/island_search.hpp"
#include "game/hook_batch.hpp"
#include "core/signal.hpp"
#include <3ds.h>
#include <array>
#include <cstring>
#include <limits>

extern "C" void gohan_island_join_callback();
namespace gohan::game::island_join {
namespace {
using namespace detail;
using Address = std::uintptr_t;
namespace search = island_search;
constexpr Address IslandMatch = 0x005122D4, JoinById = 0x00513510, Search = 0x00510114;
constexpr Address CreateIsland = 0x00513328, NativeHost = 0x007466A4, CloseIsland = 0x00514134;
constexpr Address NetMgr = 0x0094D644, NetInstance = 0x00A1C000, SessionManager = 0x0096EA7C;
constexpr Address IslandKind = 0x00513420, Room = 0x002F75CC, OwnSave = 0x00AA914C, SaveSlot = 0x00AA7990;
constexpr Address Region = 0x0094D678, RoomRequest=0x0094A3D0, NextRoom=0x0095133B;
constexpr Address MakeCriteria = 0x0040A8F0, SetMode = 0x00409F78, SetLeast = 0x0040A058,
    SetMost = 0x0040A038, SetUnknown = 0x0040A01C, SetOpened = 0x00409FE4,
    SetMatch = 0x0040A000, SetAttribute = 0x00409F94;
constexpr Address SessionList = 0x0044AD88, EndMatchLayer = 0x0044B4BC, NexMatchTable = 0x008F9530,
    NexListTable = 0x008FAADC, NexInfoTable = 0x008F9230, CriteriaTable = 0x008F9A48;
constexpr unsigned CriteriaBytes = 0xA18, ReservationFrames = 36000, QuietFrames = 120;
Gate gate;
core::Signal wired;
core::ActivityCount active;
// ゲームのフレーム処理でだけ更新。Armed公開後は予約が消えるまで読み取りだけ。
Address owner = 0, own_save = 0;
std::uint32_t wanted = 0, owner_id=0;
Intent intent = Intent::Selected;
bool new_wired = false;
unsigned mode_at_selection = 0, own_slot = 4, frames = 0, quiet = 0, validation_room = 0, owner_absent=0;
bool search_owned = false;
enum class Direct { Idle, Connect, Match, Cleanup };
Direct direct=Direct::Idle;
Address created_heap=0;
constexpr Address IslandHeap=0x0094CC5C;
constexpr CodeCheck direct_checks[] = {
    {0x006166E0,32,0x8989E267}, {0x002F6D7C,32,0x6D528523},
    {0x00283230,32,0xD301C312}, {0x00624680,32,0xB9AEECE9},
    {0x0061CEA8,32,0xFCE33B40}, {0x0061CEE0,32,0x4482B2BB},
    {0x0075D83C,32,0xEDE32F23}, {0x00625E60,32,0x6BFC8A44},
    {0x0010C49C,32,0x837DA103}
};

template<class R, class... A> R Call(Address fn, A... a) {
    return reinterpret_cast<R(*)(A...)>(fn)(a...);
}
bool Readable(Address addr, std::size_t n) {
    if (!addr || !n || n - 1 > std::numeric_limits<Address>::max() - addr) return false;
    MemInfo m{}; PageInfo p{};
    if (svcQueryMemory(&m, &p, addr) < 0 || m.state == MEMSTATE_FREE || !(m.perm & MEMPERM_READ)) return false;
    return addr >= m.base_addr && addr - m.base_addr < m.size && n <= m.size - (addr - m.base_addr);
}
template<class T> T At(Address at) {
    T value{};
    if (Readable(at, sizeof(T))) {
        std::memcpy(&value, reinterpret_cast<const void *>(at), sizeof value);
        core::AcquireFence();
    }
    return value;
}
bool Object(Address at, unsigned n) { return at >= 0x100000 && at < 0x40000000 && !(at & 3) && Readable(at,n); }
unsigned Mode(Address mgr) {
    return Object(mgr,0x132B1) ? At<std::uint8_t>(mgr + 0x13266) : 255;
}
std::uint32_t PlayerKey(Address save) {
    if (!save) return 0;
    return island_sessions::ResidentKey(At<std::uint16_t>(save+0x55A6),At<std::uint16_t>(save+0x55A6+22));
}
bool SameOwner() {
    return owner && owner == At<Address>(NetMgr) && own_save && own_save == At<Address>(OwnSave) &&
        own_slot < 4 && Readable(SaveSlot,1) && own_slot == At<std::uint8_t>(SaveSlot) && owner_id && PlayerKey(own_save)==owner_id;
}
bool ReservationOwner() {
    const auto save=At<Address>(OwnSave);
    return TravellingOwner(owner && owner==At<Address>(NetMgr),save==own_save && owner_id && PlayerKey(save)==owner_id,!save,
        Readable(SaveSlot,1) ? At<std::uint8_t>(SaveSlot) : 255,own_slot,
        At<std::uint16_t>(RoomRequest)!=0xFFFF || At<std::uint8_t>(NextRoom)!=0xA5,owner_absent);
}
unsigned CurrentRoom() { return unsigned(Call<int>(Room)); }
bool IslandMode(unsigned mode) { return mode == 3002 || mode == 33; }
bool NativeTrip(Address self) {
    const auto mgr = At<Address>(NetMgr), fw = At<Address>(NetInstance + 0xB8);
    if (!SameOwner() || Mode(mgr) != 2 || At<std::uint8_t>(mgr + 0x132B0) != 1 ||
        !Object(fw,0x156)) return false;
    const auto system = At<Address>(fw + 0x1C);
    if (!Object(system,0x32C) || self != system + 0xC || At<std::uint8_t>(system + 0x2D0) != 6) return false;
    const auto command = At<Address>(system + 0x2B8);
    return Object(command,0x32) && At<std::uint8_t>(command) == 6 &&
        At<Address>(NetMgr) == mgr && At<Address>(NetInstance + 0xB8) == fw;
}
bool MatchManager(Address mgr) {
    // 他の通信サービスへ新規作成や検索を要求しない。
    if (!Object(mgr,0xC4) || At<std::uint8_t>(mgr + 0xB5) > 2) return false;
    const auto entry = At<Address>(mgr + 0xB8 + 4 * At<std::uint8_t>(mgr + 0xB5));
    return Object(entry,4) && At<Address>(entry) == NexMatchTable &&
        At<Address>(NexMatchTable + 28) == 0x003FC8CC;
}
Address List(Address mgr) {
    // 純正一覧の型・選択欄を照合する。別サービスのリストを読まない。
    if (!MatchManager(mgr)) return 0;
    const auto list = Call<Address>(SessionList,mgr);
    return Object(list,16) && At<Address>(list) == NexListTable ? list : 0;
}
// 純正の港の自動マッチ入口が作る検索条件を保つ。定員・受付・地域等を広げない。
// 変えるのは実際の一覧の容量と、結果から選ぶIDだけ。自動作成の関数は呼ばない。
bool ConfirmAtPort(Address self, unsigned country, std::uint32_t id, Address &queried) {
    const auto mgr = At<Address>(SessionManager);
    const auto list = List(mgr);
    const auto capacity = list ? At<unsigned>(list + 8) : 0u;
    if ((capacity != 1 && capacity != island_sessions::MaxSessions) || !NativeTrip(self) ||
        !IslandMode(mode_at_selection) || At<unsigned>(IslandKind) != mode_at_selection ||
        !Object(self,0x8C)) return false;
    alignas(8) std::array<std::uint8_t, CriteriaBytes> criteria{};
    const auto rules = reinterpret_cast<Address>(criteria.data());
    if (Call<Address>(MakeCriteria,rules) != rules) return false;
    std::uint32_t table = CriteriaTable;
    std::memcpy(criteria.data(), &table, sizeof table);
    criteria[4] = 2;
    std::memcpy(criteria.data() + 12, &capacity, 4);
    // 接続設定が選んだ種類だけを使う。途中で設定が変われば拒否。
    Call<void>(SetMode,rules,mode_at_selection);
    Call<void>(SetLeast,rules,1u);
    Call<void>(SetMost,rules,4u);
    Call<void>(SetUnknown,rules,0u);
    criteria[2516] = 0;
    Call<void>(SetOpened,rules,1u);
    Call<void>(SetMatch,rules,1u);
    Call<void>(SetAttribute,rules,3u,(32u * At<std::uint8_t>(Region)) | 8u);
    Call<void>(SetAttribute,rules,4u,2u);
    Call<void>(SetAttribute,rules,5u,At<unsigned>(self + 0x60));
    Call<void>(SetAttribute,rules,2u,1u);
    Call<void>(SetAttribute,rules,1u,country);
    if (gate.State() != Phase::Checking || gate.Stopped() || !NativeTrip(self) ||
        mgr != At<Address>(SessionManager)) return false;
    // 純正ネットワークのスレッドでのみ、純正の検索を実行する。ゲーム自身の待機・エラー処理を使う。
    std::array<Address,island_sessions::MaxSessions> found{};
    queried = mgr;
    const auto n = Call<unsigned>(Search,self,rules,found.data(),capacity);
    if (n > capacity || !NativeTrip(self) || mgr != At<Address>(SessionManager) ||
        At<unsigned>(IslandKind) != mode_at_selection || gate.State() != Phase::Checking || gate.Stopped())
        return false;
    std::array<Session,island_sessions::MaxSessions> rows{};
    unsigned count = 0;
    for (unsigned i = 0; i < n; ++i) {
        const auto info = found[i];
        if (!Object(info,0x19) || At<Address>(info) != NexInfoTable) return false;
        const auto actual = At<unsigned>(info + 8);
        if (actual != id) continue;
        const auto players = At<unsigned>(info + 0xC), least = At<unsigned>(info + 0x10), most = At<unsigned>(info + 0x14);
        if (At<unsigned>(info + 4) != mode_at_selection || !least || least > most ||
            !players || players >= most || most > 4 || At<std::uint8_t>(info + 0x18) != 1) return false;
        rows[count++] = {actual,std::uint8_t(players),std::uint8_t(most),island_sessions::Reception::Open};
    }
    return FindExact({rows.data(),count},id);
}

void EndRejectedSearch(Address self, Address mgr) {
    // 検索が先に成功したが一致しなかった場合、純正の自動マッチ失敗時と同じ後始末。
    // 自分が検索した実体と同一、命令6のまま、結果欄が完了済みの場合だけ。
    if (!mgr || mgr != At<Address>(SessionManager) || !NativeTrip(self) ||
        At<std::uint8_t>(self + 0x69) != 1 || !Object(mgr,0xC4) ||
        At<std::uint8_t>(mgr + 0xA4) != 2 || At<std::uint8_t>(mgr + 0x90) < 2 ||
        At<std::uint8_t>(mgr + 0x90) > 4) return;
    const auto job = At<Address>(mgr + 0x18);
    if (!Object(job,0x68) || At<Address>(job) != 0x008F98E4 || At<Address>(job + 0x40)) return;
    MemInfo m{}; PageInfo p{};
    if (svcQueryMemory(&m,&p,self + 0x68) < 0 || !(m.perm & MEMPERM_WRITE) ||
        self + 0x69 < m.base_addr || self + 0x69 - m.base_addr >= m.size) return;
    Call<void>(EndMatchLayer,mgr);
    if (NativeTrip(self)) {
        // この二つの印を消すのは純正の失敗側の処理と同じ。
        auto *flags = reinterpret_cast<std::uint8_t *>(self + 0x68);
        flags[0] = flags[1] = 0;
    }
}

// 新規作成は純正の別入口を使う。自動マッチ、固定ID参加を一切呼ばない。
bool CreateAtPort(Address self, unsigned country) {
    const auto mgr = At<Address>(SessionManager);
    if (!new_wired || !NativeTrip(self) || !Object(self,0x8C) || !MatchManager(mgr) ||
        At<std::uint8_t>(self + 0x6B) || At<std::uint8_t>(mgr + 0x90) == 1 ||
        !IslandMode(mode_at_selection) || At<unsigned>(IslandKind) != mode_at_selection ||
        !gate.Commit()) {
        gate.CheckedFailure();
        return false;
    }
    if (!Call<int>(CreateIsland,self,country)) {
        // 純正の作成関数自身が失敗した通信層を戻す。
        gate.Joined(false);
        return false;
    }
    const bool same = mgr == At<Address>(SessionManager) && NativeTrip(self);
    const bool ok = same && At<unsigned>(IslandKind) == mode_at_selection &&
        At<unsigned>(self + 0x1C) && At<std::uint8_t>(self + 0x6B) == 1 &&
        Call<int>(NativeHost,self);
    // 通常の新規作成後の公開失敗と同じ後始末。同じ作成要求が生存中だけ。
    if (!ok && same) Call<void>(CloseIsland,self);
    gate.Joined(ok);
    // 1を受けた純正の出航処理が所有の確認・公開・渡航を続ける。
    return ok;
}

const CodeCheck new_checks[] = {
    {CreateIsland,248,0xC03CB5CA}, {0x00513AB8,32,0x7C32B6A4},
    {0x005103FC,32,0x24EE0ABA}, {0x0044A218,32,0xF28DE08C},
    {NativeHost,60,0x5ED59BDB}, {0x00733148,216,0x9240A27E},
    {0x0051612C,68,0x0461E0CF}, {0x00516278,136,0x92BB5D90},
    {CloseIsland,32,0x71A5E77B}, {0x0050FC8C,32,0x4E5480FE}
};
const CodeCheck checks[] = {
    {0x00512394,212,0x0A97C706}, {JoinById,76,0x5244B376}, {0x00513250,216,0x0D30A7DC},
    {0x0050F798,320,0x6485CF43}, {Search,32,0x3BF2316A}, {MakeCriteria,32,0x7BF01A36},
    {SetMode,32,0x5D220D61}, {SetLeast,32,0x3E19B0DD}, {SetMost,32,0x3EDA8C73},
    {SetUnknown,32,0x2D45B6AF}, {SetOpened,32,0x931A69CC}, {SetMatch,32,0x48C10885},
    {SetAttribute,32,0xEF18508E}, {SessionList,32,0xD1D5AE56}, {Room,32,0xD9B97DB2},
    {EndMatchLayer,32,0xB848230B},
    {0x00617E74,32,0xEBBD7AB5}, {0x00516128,32,0x4B82C41C}, {0x003FB1A8,32,0x5F507247}
};
const HookSpec hooks[] = {{{IslandMatch,32,0xB38C7892},
    reinterpret_cast<Address>(&gohan_island_join_callback),HookKind::Redirect}};
HookBatch batch(NativeHookBackend(),hooks);

void ReleaseSearch() {
    if (!search_owned) return;
    search::Cancel();
    if (!search::Busy()) search_owned = false;
}
}
extern "C" int gohan_island_join_route(Address self,unsigned country) {
    active.Enter();
    const auto p = gate.State();
    // 予約がない時は元の入口へ戻る。元の通信の待ち時間をプラグインの呼び出し枠に含めない。
    if (!Protected(p)) { active.Leave(); return -1; }
    const auto route = gate.Claim(NativeTrip(self),intent);
    if (route == Route::Create) {
        const bool ok = CreateAtPort(self,country);
        active.Leave();
        return ok ? 1 : 0;
    }
    if (route != Route::Target) { active.Leave(); return 0; }
    const std::uint32_t id = wanted;
    Address queried = 0;
    if (!id || !ConfirmAtPort(self,country,id,queried) || !NativeTrip(self) ||
        At<unsigned>(IslandKind) != mode_at_selection || !gate.Commit()) {
        EndRejectedSearch(self,queried); gate.CheckedFailure(); active.Leave(); return 0;
    }
    // 自動募集ではなく、ゲーム自身の固定ID参加の入口。失敗しても他室に移らない。
    // 元の入口を飛ばすので、成功後にIDを自動募集の選択欄で上書きすることもない。
    const int result = Call<int>(JoinById,self,id);
    const bool ok = result == 0 && At<unsigned>(self + 0x1C) == id && At<std::uint8_t>(self + 0x6B) == 1;
    gate.Joined(ok);
    active.Leave();
    return ok ? 1 : 0;
}
bool Wire() {
    if (wired.Get()) return true;
    if (gate.Stopped()) return false;
    wired.Set(VerifyNative(checks) && batch.Wire() == Result::Ok);
    new_wired = wired.Get() && VerifyNative(new_checks);
    return wired.Get();
}
namespace {
bool Reserve(Intent kind, std::uint32_t id_to_join) {
    if (!wired.Get() || gate.Stopped() || gate.Busy() || active.Get() || search_owned) return false;
    const auto mgr = At<Address>(NetMgr), save = At<Address>(OwnSave);
    const auto mode = At<unsigned>(IslandKind);
    const auto slot = At<std::uint8_t>(SaveSlot);
    const auto id=PlayerKey(save);
    if (!id || !Readable(SaveSlot,1) || slot >= 4 || !Object(mgr,0x132B1) || Mode(mgr) != 6 || !Object(save,4) ||
        (mode != 3002 && mode != 33) || !gate.Begin()) return false;
    owner = mgr; own_save = save; own_slot = slot; owner_id=id;
    intent = kind; wanted = id_to_join; mode_at_selection = mode; frames = quiet = 0;
    validation_room=CurrentRoom(); owner_absent=0;
    return true;
}
}
bool Start(Session selected) {
    if (!CanJoin(selected) || search::State() != search::Status::Ready ||
        !FindExact(search::Results(),selected.id) || !Reserve(Intent::Selected,selected.id)) return false;
    if (!search::Start()) { gate.ValidationFailed(false); return false; }
    search_owned = true;
    return true;
}
bool StartNew() {
    // 空の一覧でも新規作成を選べる。接続が失効していたり再検索中なら受けない。
    if (!new_wired || !CanReserveNew(search::State(),search::Available(),search::ConnectedForList()) ||
        !Reserve(Intent::New,0)) return false;
    if (gate.Arm()) return true;
    gate.ValidationFailed(false);
    return false;
}
// 一覧の貸出と通信を返してから純正の島マッチングを駆動する。
bool DepartNow() {
    if (direct!=Direct::Idle || gate.State()!=Phase::Armed || !SameOwner() ||
        Mode(owner)!=6 || CurrentRoom()!=validation_room || !VerifyNative(direct_checks) ||
        !Call<int>(0x006166E0)) return false;
    frames=0; created_heap=0; direct=Direct::Connect;
    return true;
}
namespace {
bool EnsureIslandHeap() {
    if (At<Address>(IslandHeap)) return true;
    const auto stage=At<Address>(0x0094CC48);
    if (!Object(stage,4)) return false;
    // 純正と同じ名前、親、整列。島外で新たに作る場合だけ小さいヒープを使う。
    const Address name[]={0x008FEC00,0x0010C440};
    created_heap=Call<Address>(0x002F6D7C,0x45000u,name,stage,1,0);
    if (!created_heap) return false;
    *reinterpret_cast<Address *>(IslandHeap)=created_heap;
    return true;
}
void DriveDirect() {
    if (direct==Direct::Idle) return;
    if (At<Address>(NetMgr)!=owner) { direct=Direct::Idle; gate.Cancel(true); if (!active.Get()) gate.FailedDeparture(); return; }
    const Address island=owner+0x27A0;
    if (direct==Direct::Connect) {
        if (gate.State()!=Phase::Armed || !SameOwner() || CurrentRoom()!=validation_room ||
            ++frames>3600 || Call<bool>(0x007463E4,NetInstance)) direct=Direct::Cleanup;
        else if (Call<int>(0x00617E74,owner)) {
            if (!EnsureIslandHeap()) direct=Direct::Cleanup;
            else {
                Call<void>(0x00283230);
                Call<void>(0x00624680,2);
                gate.Departing();
                Call<int>(0x0061CEA8,island);
                direct=Direct::Match;
            }
        }
    } else if (direct==Direct::Match) {
        const int result=Call<int>(0x0075D83C,island);
        if (result>0 && gate.State()==Phase::Accepted) {
            Call<int>(0x0061CEE0,island,0);
            created_heap=0;
            direct=Direct::Idle;
        } else if (result<0 || (result>0 && !active.Get())) direct=Direct::Cleanup;
    }
    if (direct==Direct::Cleanup && !active.Get()) {
        gate.Cancel(true);
        if (!Call<int>(0x00625E60)) return;
        if (created_heap && At<Address>(IslandHeap)==created_heap && CurrentRoom()==validation_room)
            Call<void>(0x0010C49D);
        created_heap=0; direct=Direct::Idle;
        gate.FailedDeparture();
    }
}
}
void Step() {
    DriveDirect();
    if (direct!=Direct::Idle) return;
    const auto p = gate.State();
    if (search_owned) {
        search::Step();
        if (p == Phase::Validating) {
            if (!SameOwner() || CurrentRoom() != validation_room || At<unsigned>(IslandKind) != mode_at_selection || gate.Stopped()) {
                gate.ValidationFailed(false); ReleaseSearch(); return;
            }
            switch (search::State()) {
            case search::Status::Connecting: case search::Status::Searching: return;
            case search::Status::Ready:
                if (FindExact(search::Results(),wanted)) { gate.Arm(); frames = 0; }
                else gate.ValidationFailed(true);
                break;
            case search::Status::Empty: gate.ValidationFailed(true); break;
            default: gate.ValidationFailed(false); break;
            }
            ReleaseSearch();
        } else if (!search::Busy()) search_owned = false;
        else if (p != Phase::Armed) search::Cancel();
    }
    if (!Protected(gate.State())) return;
    const auto mode = Mode(At<Address>(NetMgr));
    if (gate.State() == Phase::Armed) {
        if (mode == 2) { gate.Departing(); quiet = 0; }
        else if (mode != 6 || !ReservationOwner() || ++frames >= ReservationFrames ||
            At<unsigned>(IslandKind) != mode_at_selection || gate.Stopped())
            gate.Cancel(true);
    } else if (gate.State() == Phase::Departing || gate.State() == Phase::Checking) {
        if (!SameOwner() || gate.Stopped() || mode != 2) gate.Cancel(true);
    }
    // 参加処理中は純正の中止・セーブ・遷移に任せる。元の通常状態へ戻った時だけ再予約可能。
    const auto now = gate.State();
    if (!active.Get() && (now == Phase::Accepted || now == Phase::Rejecting || now == Phase::Departing)) {
        if (now == Phase::Accepted && mode==2 && At<std::uint8_t>(owner+0x132AC) &&
            At<std::uint8_t>(owner+0x132AE) && (At<std::uint8_t>(owner+0x7874+9)&4)) gate.Retire();
        else if (mode == 6 || (mode != 2 && !SameOwner() && At<Address>(NetMgr) != owner)) {
            if (++quiet >= QuietFrames) gate.Retire();
        } else quiet = 0;
    }
}
bool Busy() { return direct!=Direct::Idle || gate.Busy() || (search_owned && search::Busy()) || active.Get(); }
Status State() { return Public(gate.State()); }
void Cancel() {
    gate.Cancel(true);
    if (search_owned) ReleaseSearch();
}
void StopForExit() { gate.Stop(); }
void Shutdown() {
    StopForExit();
    Cancel();
    // 純正通信から戻るまで待つ。ただし終了を無制限には保留しない。
    // 凍結中のネイティブ通信や出航スクリプトが永久停止する場合の完全な排出は実機確認を要する。
    unsigned idle = 0;
    for (unsigned i = 0; i < 300; ++i) {
        {
            PausedGame pause;
            const auto current = At<Address>(NetMgr);
            const auto mode = Mode(current);
            if (!active.Get() && (mode == 6 || (mode != 2 && current != owner))) ++idle;
            else idle = 0;
            if (!active.Get() && (!Protected(gate.State()) || idle >= QuietFrames)) {
                batch.ShutdownStopped(); wired.Set(false); return;
            }
        }
        svcSleepThread(10000000);
    }
    batch.Shutdown();
    wired.Set(false);
}
}