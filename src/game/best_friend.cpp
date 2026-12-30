#include "game/best_friend.hpp"
#include "game/best_friend_model.hpp"
#include "game/bottom_screen.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "core/signal.hpp"
#include "core/sync.hpp"
#include <3ds.h>
#include <cstring>
#include <limits>

extern "C" void gohan_best_friend_stop_callback();
namespace gohan::game::best_friend {
namespace {
using namespace detail;
using Address = std::uintptr_t;
constexpr Address Manager = generated::g_NetGameMgrPtr_addr;
constexpr Address OwnSave = 0x00AA914C, SaveSlot = 0x00AA7990, OwnActor = 0x00AA7994;
constexpr Address Scene = 0x0094A3D8, RoomRequest = 0x0094A3D0, NextRoom = 0x0095133B;
constexpr Address SceneEntering = 0x0094A3C9, SceneFade = 0x0094A3CF;
constexpr Address ToolBackup = 0x00AA90DC, PocketBackup = 0x00AA90E0;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr Address NetInstance = 0x00A1C000, NetError = 0x007463E4, ErrorLevel = 0x00746354;
constexpr Address AutoStart = 0x0062B71C, StartService = 0x00628A08, StopService = 0x00628BA8;
constexpr Address ErrorStop = 0x0062A994; // 純正フレンド更新のエラーによる停止呼出の戻り先。
constexpr unsigned ServiceOffset = 0x7874, ManagerBytes = 0x132B5, Resident = 21926, Consent = 0x571F;

constexpr Address FriendFlags = 0x0097C02C, FriendBuffer = 0x0097C030, FriendInvalid = 0x0097C044;
constexpr CodeCheck Checks[] = {
    {AutoStart,192,0x3353084C}, {0x00625E94,48,0x51E207F3},
    {StartService,32,0x1A47C5BB}, {NetError,32,0x6B10F69B}, {ErrorLevel,32,0xC53BB6E7},
    {0x0062A950,68,0x6D2DDE11}, {0x0075E86C,32,0xD4105A3A},
    {0x002FB900,32,0x1DE4E47E}, {0x001DF810,32,0x83446A08},
    {0x0027E940,56,0x5C71C153},
    {0x00625EFC,52,0x80DB7390}, {0x00847878,36,0x349A348D},
};
const HookSpec Hooks[] = {{{StopService,32,0x3B20A161},
    reinterpret_cast<Address>(&gohan_best_friend_stop_callback), HookKind::Redirect}};
HookBatch batch(NativeHookBackend(), Hooks);
core::Signal wired, enabled, island_busy, exiting, cancel_all, cancel_error;
core::SpinMutex recovery_lock;
Recovery recovery;
core::ActivityCount activity;
struct Activity {
    Activity() { activity.Enter(); }
    ~Activity() { activity.Leave(); }
};

bool Area(Address address, std::size_t size) {
    if (!address || !size || size - 1 > std::numeric_limits<Address>::max() - address) return false;
    MemInfo region{}; PageInfo page{};
    return R_SUCCEEDED(svcQueryMemory(&region, &page, address)) &&
        region.state != MEMSTATE_FREE && (region.perm & MEMPERM_READ) &&
        address >= region.base_addr && address - region.base_addr < region.size &&
        size <= region.size - (address - region.base_addr);
}
template<class T> bool Read(Address address, T &value) {
    if (!Area(address, sizeof value)) return false;
    std::memcpy(&value, reinterpret_cast<const void *>(address), sizeof value);
    core::AcquireFence();
    return true;
}
template<class T> T At(Address address) { T value{}; Read(address, value); return value; }
bool Object(Address address, std::size_t size) {
    return address >= 0x100000 && address < 0x40000000 && !(address & 3) && Area(address,size);
}
Owner ReadOwner() {
    Owner o{};
    o.manager = At<Address>(Manager);
    o.save = At<Address>(OwnSave);
    if (!Object(o.manager, ManagerBytes) || !Object(o.save, Consent+1)) return {};
    const auto raw = At<std::uint8_t>(SaveSlot);
    // 通信中は本人の写しがキャッシュ枠に移る。元の村の枠は純正の復帰処理と同じ欄。
    const auto village = [&] {
        return VillageSlot(raw, At<std::uint8_t>(o.manager+0x13266), At<std::uint8_t>(o.manager+0x1329C));
    };
    o.slot = village();
    if (o.slot >= 4) return {};
    const auto player = At<std::uint16_t>(o.save+Resident), town = At<std::uint16_t>(o.save+Resident+22);
    if (!player || !town || At<Address>(Manager) != o.manager || At<Address>(OwnSave) != o.save ||
        At<std::uint8_t>(SaveSlot) != raw || village() != o.slot) return {};
    o.resident = (std::uint32_t(town)<<16)|player;
    return o;
}
bool Alone(Address manager) {
    const auto own = At<std::uint8_t>(manager+0x13268);
    const auto peers = At<std::uint8_t>(manager+0x1326C)&0xFu;
    return At<std::uint8_t>(manager+0x13266)==6 && At<std::uint8_t>(manager+0x13267)==6 &&
        (!peers || (own<4 && !(peers&~(1u<<own)))) && At<std::uint8_t>(manager+0x1326F)<=1 &&
        !At<std::uint8_t>(manager+0x1326B) && !At<std::uint8_t>(manager+0x132AD) &&
        !At<std::uint8_t>(manager+0x132B4);
}
bool FieldStable() {
    if (!At<Address>(Scene) || At<std::uint16_t>(RoomRequest)!=0xFFFF || At<std::uint8_t>(NextRoom)!=0xA5 ||
        At<std::uint8_t>(SceneEntering) || At<std::uint8_t>(SceneFade) || At<Address>(ToolBackup) ||
        At<std::uint16_t>(PocketBackup) || !At<Address>(OwnActor) || At<Address>(SaveThread) ||
        At<unsigned>(SaveIoOffset) || At<unsigned>(SaveIoSize)) return false;
    const auto screen = ReadBottomScreen();
    return screen.available && screen.room != 0x63 &&
        screen.field_ready && screen.screen_gone &&
        !screen.menu_open && !screen.keyboard_open;
}
bool FriendsReady(const Owner &owner) {
    // 純正のファイル読み込み完了と同じ旗。プレイヤー切替等の途中では読まない。
    const auto flags = At<std::uint8_t>(FriendFlags);
    return (At<std::uint8_t>(owner.save+Consent)&0x40) && (flags&~At<std::uint8_t>(FriendInvalid)) &&
        Object(At<Address>(FriendBuffer),4);
}
bool SafeNetwork(bool &error) {
    Address framework = 0;
    if (!Read(NetInstance+0xB8,framework)) return false;
    if (!framework) return true; // サービスの開始が必要な通常場面。
    if (!Object(framework,0x156)) return false;
    error = reinterpret_cast<bool(*)(Address)>(NetError)(NetInstance) &&
        reinterpret_cast<unsigned(*)(Address)>(ErrorLevel)(NetInstance)>=2;
    return At<Address>(NetInstance+0xB8)==framework && !At<std::uint8_t>(framework+0x30) &&
        !At<std::uint8_t>(framework+0x144) && !error;
}
Observation ReadState() {
    Observation s;
    s.island = island_busy.Get();
    s.owner = ReadOwner();
    if (!s.owner.Valid() || s.island) return s;
    Services services{};
    if (!Read(s.owner.manager+ServiceOffset,services)) return s;
    s.service = Inspect(services);
    const bool network_safe = SafeNetwork(s.error);
    s.safe = s.service==Service::Disconnected && network_safe && Alone(s.owner.manager) &&
        FieldStable() && FriendsReady(s.owner) && ReadOwner()==s.owner;
    return s;
}
void ApplyCancel() {
    if (cancel_all.Take()) recovery.Cancel();
    if (cancel_error.Take()) recovery.CancelError();
}
}

extern "C" void gohan_best_friend_stop(Address service, unsigned index, Address caller) {
    Activity doing;
    if (!wired.Get() || exiting.Get() || index!=3) return;
    const auto manager = At<Address>(Manager);
    const auto action = ClassifyStop(index,manager && service==manager+ServiceOffset,
        caller==ErrorStop,enabled.Get());
    if (action==StopAction::Ignore) return;
    // 手動の切断・終了・他通信の純正切替は、既存の候補より常に優先する。
    if (action==StopAction::Cancel) {
        // 通信全体の終了がエラー停止の後にサービス3を再度止める場合は、復帰要求を残す。
        if (caller!=0x006169F4) cancel_all.Set();
        return;
    }
    if (!recovery_lock.TryLock()) return;
    ApplyCancel();
    const auto owner = ReadOwner();
    if (owner.manager==manager && enabled.Get() && !exiting.Get())
        recovery.Arm(Reason::NetworkError,owner);
    recovery_lock.Unlock();
}

bool Wire() {
    PausedGame pause;
    if (exiting.Get()) return false;
    if (wired.Get()) return true;
    if (!VerifyNative(Checks) || batch.Wire()!=Result::Ok) return false;
    enabled.Set(false); cancel_all.Set();
    wired.Set(); return true;
}
void Shutdown() {
    wired.Set(false); enabled.Set(false); cancel_all.Set();
    for (unsigned i=0;i<64;++i) {
        {
            PausedGame pause;
            if (!activity.Get()) { batch.ShutdownStopped(); return; }
        }
        svcSleepThread(1000000);
    }
    // フレームや通信が止まっていても無限には待たない。純正の接続自体は変更しない。
    batch.Shutdown();
}
void StopForExit() { exiting.Set(); enabled.Set(false); cancel_all.Set(); }
Result Set(bool on) {
    if (!wired.Get() || exiting.Get()) return Result::Unsupported;
    if (!on) cancel_error.Set();
    enabled.Set(on);
    return Result::Ok;
}
bool IsActive() { return wired.Get() && enabled.Get() && !exiting.Get(); }
void SetIslandBusy(bool busy) { island_busy.Set(busy); }
void MarkStartup() {
    Activity doing;
    if (!wired.Get() || exiting.Get() || island_busy.Get() || !recovery_lock.TryLock()) return;
    ApplyCancel();
    recovery.Arm(Reason::Startup,ReadOwner());
    recovery_lock.Unlock();
}
void Step() {
    Activity doing;
    if (!wired.Get() || exiting.Get() || !recovery_lock.TryLock()) return;
    ApplyCancel();
    if (recovery.Pending()==Reason::None) { recovery_lock.Unlock(); return; }
    const auto state = ReadState();
    const auto request = recovery.Step(state,enabled.Get());
    recovery_lock.Unlock();
    if (request==Reason::None || exiting.Get() || !wired.Get() || cancel_all.Get() ||
        (request==Reason::NetworkError && (!enabled.Get() || cancel_error.Get()))) return;
    // 純正条件を確認した後で、別の通信や手動停止に入っていないかをもう一度確かめる。
    const auto final = ReadState();
    if (final.safe && final.owner==state.owner && !final.island && !exiting.Get() && !cancel_all.Get() &&
        (request!=Reason::NetworkError || (enabled.Get() && !cancel_error.Get()))) {
        if (request==Reason::Startup) reinterpret_cast<void(*)()>(AutoStart)();
        else {
            // 既にONだった接続を戻す。起動時専用の判定を再実行しない。
            reinterpret_cast<int(*)()>(0x00625E94)();
            if (recovery_lock.TryLock()) {
                recovery.Retry(state.owner);
                recovery_lock.Unlock();
            }
        }
    }
}
} // namespace gohan::game::best_friend
