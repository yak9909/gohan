#include "game/card_dream.hpp"

#ifdef __arm__
#include "game/bottom_screen.hpp"
#include "game/card_lifecycle.hpp"
#include "core/signal.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstddef>
#include <cstring>

namespace gohan::game::card::dream {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// ソパカの夢番地表示、夢見の館の12桁数字入力とその後始末。
constexpr Address NumberInit = 0x002C9258, NumberFinish = 0x002C9200, NumberNeutral = 0x002C8D24;
constexpr Address NumberOut = 0x002C8C94, NumberOutWait = 0x002C8CC8, NumberDone = 0x002C8BDC;
constexpr Address ChangeState = 0x0081873C, TenkeyClose = 0x006F49F0;
constexpr Address Request = 0x006D2304, NumberVtable = 0x008EC854;
constexpr Address DreamDisplay = 0x006AE9E8, OwnPassport = 0x0094A00C, PassportVtable = 0x008E91EC;
constexpr Address GetDream = 0x0076FABC, HasDream = 0x0076FAF8, SetDream = 0x006EEF04;
constexpr Address SharedNumber = 0x00949DA8, RequestedMenu = 0x00949D1F, RequestedArg = 0x00949D20;
constexpr Address RequestedTitle = 0x00949D6C;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned Kind = 54, DreamOffset = 0x56F0, NetFlag = 0x132AD;
constexpr unsigned NumberBytes = 0x3149, NumberMode = 36, ResultByte = 0x3148;
constexpr unsigned NumberValue = 0x470, NumberCount = 0x478, NumberEntered = 0x1909;
constexpr unsigned BackPane = 80 + 1032, PassportContent = 2048, PassportLayout = 1212;
static_assert(DreamOffset + 10 <= sizeof(AcnlPlayerSave));
bool ready = false;
core::Signal stopping;
InputSession session;
// 要求を出した時のゲームの生値。停止時にはゲームの関数を呼ばず一致を調べる。
struct Context {
    Address manager = 0, garden = 0, net = 0;
    std::uint32_t scene = 0, actor = 0, save = 0, resident = 0;
    std::uint8_t room = 0, own = 0, peers = 0;
    bool operator==(const Context &) const = default;
};
Context beforeContext;
std::uint64_t oldShared = 0, finalShared = 0;
std::uint8_t oldResult = 0, finalResult = 0;
bool initialized = false, abortedOut = false;

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(out))) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(out));
    return true;
}
bool Accessible(Address address, std::size_t size, unsigned permissions) {
    MemInfo area; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
        (area.perm & permissions) == permissions && address >= area.base_addr && address - area.base_addr <= area.size &&
        size <= area.size - (address - area.base_addr);
}
bool Writable(Address address, std::size_t size) { return Accessible(address, size, MEMPERM_READ | MEMPERM_WRITE); }
// 停止済みスレッドではゲームの毎フレーム用読取キャッシュに頼らない。
template<class T> bool LoadDirect(Address address, T &out) {
    if (!Accessible(address, sizeof(out), MEMPERM_READ)) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(out));
    return true;
}
template<class T> void Store(Address address, const T &value) {
    std::memcpy(reinterpret_cast<void *>(address), &value, sizeof(value));
}
bool ReadContext(Context &out) {
    const auto &fields = switch_watch::Fields;
    std::uint8_t next = 0, online = 0, backupItems = 0, backupClothes = 0;
    std::uint16_t requested = 0;
    std::uint32_t backupTool = 0;
    const bool complete = LoadDirect(g_BsMenuMgr_addr, out.manager) && memory::IsHeapPointer(out.manager) &&
        LoadDirect(g_GardenSaveBasePtr_addr, out.garden) && memory::IsHeapPointer(out.garden) &&
        LoadDirect(g_NetGameMgrPtr_addr, out.net) && memory::IsHeapPointer(out.net) &&
        LoadDirect(out.net + NetFlag, online) && !online &&
        LoadDirect(out.net + 78440, out.own) && LoadDirect(out.net + 78444, out.peers) &&
        (!(out.peers & 0xF) || (out.own < 4 && !(out.peers & 0xF & ~(1u << out.own)))) &&
        LoadDirect(fields[switch_watch::Room].address, out.room) &&
        LoadDirect(fields[switch_watch::NextRoom].address, next) && next == 0xA5 &&
        LoadDirect(fields[switch_watch::Requested].address, requested) && requested == 0xFFFF &&
        LoadDirect(fields[switch_watch::Scene].address, out.scene) && out.scene &&
        LoadDirect(fields[switch_watch::Actor].address, out.actor) && out.actor &&
        LoadDirect(fields[7].address, out.save) && LoadDirect(fields[8].address, out.resident) &&
        LoadDirect(fields[switch_watch::FirstBackup].address, backupTool) && !backupTool &&
        LoadDirect(fields[switch_watch::FirstBackup + 1].address, backupItems) && !backupItems &&
        LoadDirect(fields[switch_watch::FirstBackup + 2].address, backupClothes) && !backupClothes;
    out.peers &= 0xF;
    return complete;
}
bool SameContext() {
    Context now;
    return session.Busy() && ReadContext(now) && now == beforeContext;
}
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) &&
        !thread && !offset && !size;
}
bool Own(Address owner) {
    if (!owner || !ready || !IdleSave()) return false;
    switch_watch::Sample s;
    if (!switch_watch::Read(s) || s[switch_watch::NextRoom] != 0xA5 ||
        s[switch_watch::Requested] != 0xFFFF || !s[switch_watch::Scene] || !s[switch_watch::Actor] ||
        s[switch_watch::FirstBackup] || s[switch_watch::FirstBackup + 1] || s[switch_watch::FirstBackup + 2]) return false;
    Address net = 0, garden = 0;
    if (!Load(g_NetGameMgrPtr_addr, net) || !memory::IsHeapPointer(net) ||
        !memory::Readable(net + 0x13268, NetFlag - 0x13268 + 1) || !clock::Offline() ||
        !Load(g_GardenSaveBasePtr_addr, garden) || !memory::IsHeapPointer(garden)) return false;
    auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (slot >= 4 || owner != garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave)) return false;
    if (reinterpret_cast<Address>(player::LocalSave()) != owner ||
        reinterpret_cast<Address>(reinterpret_cast<Save_GetCurrentPlayer_t>(Save_GetCurrentPlayer_addr)()) != owner) return false;
    return !(owner & 7) && Writable(owner + DreamOffset, 10);
}
bool ReadSaved(Address owner, SavedAddress &out) {
    const Address field = owner + DreamOffset;
    return Load(field, out.raw) && Load(field + 8, out.flags) && Load(field + 9, out.legacy);
}
bool Has(Address owner) { return reinterpret_cast<bool (*)(Address)>(HasDream)(owner + DreamOffset); }
std::uint64_t Decoded(Address owner) {
    return reinterpret_cast<std::uint64_t (*)(Address)>(GetDream)(owner + DreamOffset);
}
bool Apply(Address owner, std::uint64_t value, const SavedAddress &before) {
    if (stopping.Get() || value > Maximum || !Own(owner) || !SameContext()) return false;
    SavedAddress now;
    if (!ReadSaved(owner, now) || now != before) return false;
    if (Has(owner) && Decoded(owner) == value) return true; // 値が同じなら旧方式の欄も維持。
    // 旧方式の上位欄を持つ品で生の値だけ一致すると、純正設定関数は旧欄を消さない。
    if (now.raw == value && now.legacy) return false;
    // 純正の設定ルーチンは有効bitを立て、異なる番号だけを書き、旧方式の付加欄を消す。
    if (stopping.Get()) return false;
    reinterpret_cast<void (*)(Address, unsigned, std::uint64_t, unsigned)>(SetDream)(owner + DreamOffset, 0, value, 1);
    SavedAddress after;
    return ReadSaved(owner, after) && after.raw == value && after.flags == (now.flags | 1u) &&
        (after.legacy == (now.raw == value ? now.legacy : 0));
}
bool Idle() { return reinterpret_cast<bool (*)()>(Menu_IsIdleAndEmpty_addr)(); }
bool Number(Address child) {
    Address table = 0;
    std::uint8_t mode = 0;
    return memory::IsHeapPointer(child) && memory::Readable(child, NumberBytes) &&
        Load(child, table) && table == NumberVtable && Load(child + NumberMode, mode) && mode == Kind;
}
bool OnlyScreen(Address child, Address head) {
    Address table = 0, actor = 0, next = 0;
    std::uint8_t mode = 0;
    return memory::IsHeapPointer(child) && head == child + 20 &&
        LoadDirect(child, table) && table == NumberVtable && LoadDirect(child + NumberMode, mode) && mode == Kind &&
        LoadDirect(head + offsetof(AcnlMenuScreenNodeF006, actor), actor) && actor == child &&
        LoadDirect(head + offsetof(AcnlMenuScreenNodeF006, next), next) && !next;
}
bool ReadMenu(ShutdownImage &out) {
    Address head = 0;
    std::uint8_t state = 0, menu = 0, arg = 0;
    int title = 0;
    if (!LoadDirect(g_MenuScreenListHead_addr, head) || !LoadDirect(g_MenuOpenState_addr, state) ||
        !LoadDirect(RequestedMenu, menu) || !LoadDirect(RequestedArg, arg) || !LoadDirect(RequestedTitle, title)) return false;
    out = {SameContext(), !head, OnlyScreen(session.Child(), head), state, menu, arg, title};
    return true;
}
bool CancelPending() {
    ShutdownImage image;
    if (!ReadMenu(image) || !CancelQueued(session.Child() != 0, image) ||
        !Writable(g_MenuOpenState_addr, 1)) return false;
    // 一致した未生成要求だけを純正の生成失敗と同じ待機状態に戻す。
    // 停止前に生成処理がstate2を読み込んでいた場合も、題名を別の値にすり替えない。
    Store(g_MenuOpenState_addr, std::uint8_t(1));
    return true;
}
bool CancelOut() {
    ShutdownImage image;
    const auto child = session.Child();
    Address calc = 0, adjust = 0;
    std::uint8_t result = 0;
    if (!ReadMenu(image) || !image.ownScreen || !LoadDirect(child + 52, calc) || !LoadDirect(child + 56, adjust) || adjust ||
        !LoadDirect(child + ResultByte, result) || !Writable(child + ResultByte, 1) ||
        !CancelOwnOut(session.Finished(), image, calc == NumberOut || calc == NumberOutWait || calc == NumberDone, result)) return false;
    // 退場の途中なら取消の結果だけを使う。既に決定で書いた共有値も、同じ値でまだ通知前の時だけ返す。
    std::uint64_t number = 0, shared = 0;
    std::uint8_t published = 0;
    if (LoadDirect(child + NumberValue, number) && LoadDirect(SharedNumber, shared) &&
        LoadDirect(g_MenuInputResult_addr, published) && RestoreOutNumber(result, shared, number, published, oldResult) &&
        Writable(SharedNumber, 8)) Store(SharedNumber, oldShared);
    Store(child + ResultByte, std::uint8_t(0));
    return true;
}
void RestoreNotification() {
    ShutdownImage image;
    std::uint64_t current = 0;
    std::uint8_t result = 0;
    if (ReadMenu(image) && LoadDirect(SharedNumber, current) && LoadDirect(g_MenuInputResult_addr, result) &&
        RestorePublished(session.Finished(), image, current, result, finalShared, finalResult) &&
        Writable(SharedNumber, 8) && Writable(g_MenuInputResult_addr, 1)) {
        Store(SharedNumber, oldShared);
        Store(g_MenuInputResult_addr, oldResult);
    }
}
void ClearSession() {
    session.Clear();
    beforeContext = {};
    oldShared = finalShared = 0;
    oldResult = finalResult = 0;
    initialized = abortedOut = false;
}
bool Seed(Address child, InitialNumber seed) {
    if (!seed.digits) return true;
    Address pane = 0;
    std::uint8_t flags = 0;
    if (!Load(child + BackPane, pane) || !memory::IsHeapPointer(pane) ||
        !Load(pane + offsetof(NwLytPane, flags), flags) ||
        !Writable(pane + offsetof(NwLytPane, flags), 1) || !Writable(child + NumberValue, 9) ||
        !Writable(child + NumberEntered, 1)) return false;
    // 純正 TenkeyPad と同じ状態にする。数字表示は次の通常更新に任せる。
    Store(child + NumberValue, seed.value);
    Store(child + NumberCount, std::uint8_t(seed.digits));
    Store(child + NumberEntered, std::uint8_t(1));
    Store(pane + offsetof(NwLytPane, flags), std::uint8_t(flags | 1u));
    return true;
}
__attribute__((noinline)) int OnInit(Address child) {
    CallbackScope scope;
    auto &ctx = CTRPluginFramework::HookContext::GetCurrent();
    const auto result = ctx.OriginalFunction<int>(child);
    ShutdownImage image;
    Address head = 0;
    if (!session.Busy() || session.Child() || !Number(child) || !ReadMenu(image) ||
        !image.sameContext || image.menu != Kind || image.arg || image.title != -1 ||
        (image.state != 1 && image.state != 3) || !LoadDirect(g_MenuScreenListHead_addr, head) ||
        !OnlyScreen(child, head) || !session.Attach(child)) return result;
    initialized = !stopping.Get() && Own(session.Owner()) && Seed(child, session.Seed());
    if (!initialized) session.Abort();
    return result;
}
__attribute__((noinline)) int OnFinish(Address child) {
    CallbackScope scope;
    auto &ctx = CTRPluginFramework::HookContext::GetCurrent();
    if (stopping.Get()) session.Abort();
    ShutdownImage image;
    const bool ours = session.Busy() && session.Child() == child && Number(child) &&
        ReadMenu(image) && image.sameContext && image.ownScreen;
    if (ours && session.Aborted()) CancelOut();
    std::uint8_t result = 0;
    const bool captured = ours && Load(child + ResultByte, result);
    const auto native = ctx.OriginalFunction<int>(child);
    if (captured && Load(SharedNumber, finalShared) && Load(g_MenuInputResult_addr, finalResult)) {
        if (stopping.Get() || result != finalResult) session.Abort();
        session.End(child, result, finalShared);
    }
    return native;
}
__attribute__((noinline)) void *OnDisplay(Address content, Address field, unsigned published) {
    CallbackScope scope;
    auto &ctx = CTRPluginFramework::HookContext::GetCurrent();
    Address active = 0, table = 0;
    const Address passport = content >= PassportContent ? content - PassportContent : 0;
    const Address owner = field >= DreamOffset ? field - DreamOffset : 0;
    // 最初のプロフィール描画は本人カードの大域ポインタを置く前にも行われる。
    const bool ours = !stopping.Get() && memory::IsHeapPointer(passport) && Load(OwnPassport, active) &&
        (!active || active == passport) && Load(passport, table) && table == PassportVtable &&
        Own(owner);
    auto *result = ctx.OriginalFunction<void *>(content, field, ours ? 1u : published);
    if (ours && !Has(owner) && memory::Readable(content + PassportLayout, sizeof(SsysMaLayoutNode))) {
        auto *pane = reinterpret_cast<SsysMaLayoutNode_FindPane_t>(SsysMaLayoutNode_FindPane_addr)(
            reinterpret_cast<SsysMaLayoutNode *>(content + PassportLayout), "N_dream_00");
        const auto address = reinterpret_cast<Address>(pane) + offsetof(NwLytPane, flags);
        std::uint8_t flags = 0;
        if (pane && Load(address, flags) && Writable(address, 1)) Store(address, std::uint8_t(flags | 1));
    }
    return result;
}
const HookSpec Hooks[] = {
    {{NumberInit, 32, 0x413D2EDC}, reinterpret_cast<Address>(OnInit), HookKind::Mitm},
    {{NumberFinish, 32, 0x7C85921D}, reinterpret_cast<Address>(OnFinish), HookKind::Mitm},
    {{DreamDisplay, 32, 0xA33CF377}, reinterpret_cast<Address>(OnDisplay), HookKind::Mitm},
};
HookBatch batch(NativeHookBackend(), Hooks);
constexpr CodeCheck Checks[] = {
    {SetDream, 32, 0xCCDB76AC}, {GetDream, 32, 0x31D453CB}, {HasDream, 32, 0x17469C48},
    {Request, 24, 0x9A56BE4C}, {ChangeState, 32, 0xDBF4EE4A}, {TenkeyClose, 16, 0xB89DBFD0},
    {NumberOut, 32, 0xF45D3842}, {NumberNeutral, 32, 0x83AD7DEB},
    {NumberOutWait, 32, 0x71CE792B}, {NumberDone, 4, 0xEA0B21DE},
    {Menu_RequestOpen_addr, 32, 0xC172B928}, {Menu_IsIdleAndEmpty_addr, 16, 0x318D59B4},
    {Save_GetCurrentPlayer_addr, 24, 0xEA15A663}, {vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD},
};
void TryCancel() {
    if (CancelPending() || CancelOut()) return;
    const auto child = session.Child();
    ShutdownImage image;
    Address calc = 0, adjust = 0;
    if (abortedOut || !child || !ReadMenu(image) || !OwnResult(image) || !image.ownScreen || !Number(child) ||
        !Load(child + 52, calc) || calc != NumberNeutral || !Load(child + 56, adjust) || adjust ||
        !Writable(child + ResultByte, 1)) return;
    // 決定/取消の純正枝が行う Tenkey の停止と、同じ退場状態への移行。
    Store(child + ResultByte, std::uint8_t(0));
    reinterpret_cast<void (*)(Address)>(TenkeyClose)(child + 80);
    reinterpret_cast<void (*)(Address, Address, int)>(ChangeState)(child + 40, NumberOut, 0);
    abortedOut = true;
}
}

bool Wire() {
    if (ready) return true;
    stopping.Set(false);
    ready = VerifyNative(Checks) && batch.Wire() == Result::Ok;
    return ready;
}
bool Busy() { return session.Busy(); }
void RequestShutdown() { stopping.Set(); }
void Shutdown() {
    RequestShutdown();
    if (Busy()) {
        session.Abort();
        // 最終停止では純正の画面関数を呼ばない。所有を確認できたデータだけ後始末し、
        // フレームが進まなくても保存への接続とフックを残さない。
        CancelPending();
        CancelOut();
        RestoreNotification();
    }
    ClearSession();
    ready = false;
    batch.ShutdownStopped();
}
bool CanBegin(Address owner) {
    return !stopping.Get() && !Busy() && Own(owner) && Writable(SharedNumber, 8) && Writable(g_MenuInputResult_addr, 1);
}
bool Begin(Address owner) {
    if (!CanBegin(owner) || !Idle()) return false;
    std::uint32_t flags = 0;
    SavedAddress saved;
    Context context;
    if (!Load(vc_MENU_FLAGS_addr, flags) || !(flags & 4u) || !ReadSaved(owner, saved) || !ReadContext(context) ||
        !Load(SharedNumber, oldShared) || !Load(g_MenuInputResult_addr, oldResult)) return false;
    const auto initial = Initial(Decoded(owner), Has(owner));
    if (stopping.Get() || !session.Begin(owner, saved, initial)) return false;
    beforeContext = context;
    initialized = abortedOut = false;
    if (reinterpret_cast<int (*)(int, int)>(Request)(Kind, -1)) return true;
    ClearSession();
    return false;
}
void Abort() {
    session.Abort();
    if (Busy()) TryCancel();
}
PollResult Step() {
    if (!Busy()) return PollResult::Failed;
    if (stopping.Get() || !Own(session.Owner())) session.Abort();
    if (session.Aborted()) TryCancel();
    if (!Idle()) return PollResult::Pending;
    const auto owner = session.Owner();
    SavedAddress saved;
    const bool finished = !stopping.Get() && initialized && session.Valid() && !session.Aborted() &&
        Own(owner) && SameContext() && ReadSaved(owner, saved);
    bool success = finished;
    if (finished && finalResult == 1)
        success = session.Commit(owner, saved, stopping.Get()) && Apply(owner, session.Number(), saved);
    // 共有値は同じ本人・要求・自分の通知のままの場合にだけ組で戻す。
    RestoreNotification();
    ClearSession();
    return success ? PollResult::Finished : PollResult::Failed;
}
} // namespace gohan::game::card::dream
#else
namespace gohan::game::card::dream {
bool Wire() { return false; }
void RequestShutdown() {}
void Shutdown() {}
bool CanBegin(std::uintptr_t) { return false; }
bool Begin(std::uintptr_t) { return false; }
PollResult Step() { return PollResult::Failed; }
void Abort() {}
bool Busy() { return false; }
} // namespace gohan::game::card::dream
#endif
