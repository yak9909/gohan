#include "game/island_village_list.hpp"
#include "game/island_matching.hpp"
#include "game/island_village_list_model.hpp"
#include "core/crc32.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/generated/api.hpp"
#include "game/heap.hpp"
#include "game/hook_batch.hpp"
#include "game/input_hook.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <array>
#include <cstring>

namespace gohan::game::island_village_list {
#ifdef GOHAN_DEV
// 失敗したフレームでだけ記録し、返却時には上書きしない。
// globals: import, MatchingListの2ポインタ, StageHeap, menu manager,
// head, tail, menu state/idを含む語, flags。ro/fileは下のCapture欄を参照。
struct ListDebug {
    unsigned reason, globals[9], roManager, node, parent, actor;
    unsigned ro[3], file[3], actorInit, listInit, profile, heapFree, heapLargest, heapKind;
};
[[gnu::used]] ListDebug list_debug{};
#endif
namespace {
using namespace generated;
using detail::Identity;
namespace matching = island_matching;
using Address = std::uintptr_t;
constexpr unsigned Station = 2, Menu = 0x77, Profile = 595;
constexpr Address StationImport = 0x001504F8, Unloaded = 0x007B1428;
constexpr Address Request = Menu_RequestOpen_addr, OpenProfile = 0x00528C60, PollOpen = 0x006D10A8;
constexpr Address CanPoll = 0x005CDAE4, MenuId = 0x00949D1F, SelectedResult = 0x00949D58;
constexpr Address MenuProfiles = 0x009863E4, MenuTail = 0x00986504;
constexpr Address Scene = 0x0094A3D8, RoomRequest = 0x0094A3D0, NextRoom = 0x0095133B;
constexpr Address RoManager = 0x0094B698, DllHeap = 0x0094CCB4, SafeString = 0x008FEC00, RoTable = 0x008F3074;
constexpr Address RegisterModule = 0x006A388C, CreateModules = 0x006A459C,
    LoadModule = 0x00569D94, UnloadModule = 0x00569DDC, UnlinkModule = 0x0013C8F4,
    DestroyModule = 0x006B0B30;
constexpr unsigned ObjectBytes = 0x77B8, ListOffset = 0xF9C;
constexpr unsigned CountAt = 0x9C4, SetupAt = 0x9DC, SelectedAt = 0xAE8;
constexpr unsigned FirstText = 0x14C4, FirstStride = 68, SecondText = 0x2F54, SecondStride = 64;
constexpr unsigned TextData = 24, PeopleAt = 0x4854, RowMax = 100;
constexpr unsigned ActorCalcSlot = 9, FillSlot = 13;
constexpr unsigned ActorSlots = 25, ListSlots = 26;
constexpr unsigned MainState = 52, MainAdjust = 56, BackgroundShown = 954;
constexpr unsigned ResultIndex = 0x77B0, ResultAccepted = 0x77B7;
constexpr unsigned CommonButton = 0x609C, ListLayout = 0x298;
constexpr unsigned RowControl = 0xA00;
constexpr unsigned DetailNodeBytes = 0x518, ButtonNodes = 0x108, ButtonNodeCount = 0x10C, ButtonWord = 0x404;
constexpr Address DecideAnim = 0x002F6694;
constexpr unsigned DetailLayout = 0x3E4, DetailShown = 0x506, DetailButton = 0x6BE4;
constexpr unsigned DetailEnter = 0x6CC, DetailLeave = 0x6F4, ListLocked = 0x77B4;
constexpr unsigned ResetSelectionAt = 0xB78, RefreshAt = 0x6C68, ButtonDisabled = 0xD4;
constexpr Address ButtonCount = 0x002CD974, ButtonText = 0x00268DA4, ButtonKeys = 0x00268CA0;
constexpr Address ButtonAttach = 0x00268E00, ButtonSound = 0x00268C44, ButtonShow = 0x002CD7E8;
constexpr Address ClearTouchSelection = 0x002F6AE4, ClearAllTouches = 0x002F6E78;
namespace input = core::input_block::part;
using detail::TicketPhase;
using detail::TicketAction;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr unsigned Constructor = 0x2938, ActorTableAt = 0x2BC4, ListTableAt = 0xA1AC;
constexpr unsigned ActorCalcAt = 0x22C8, FillAt = 0x9D00, WaitAt = 0xA14, NoWaitAt = 0xA10;
constexpr unsigned SetStateAt = 0x6D78, LeaveAt = 0xD24, Descriptor = 0xB5C;

constexpr CodeCheck StaticChecks[] = {
    {Request,32,0xC172B928}, {OpenProfile,32,0x791DA831}, {PollOpen,32,0x2125EF78},
    {CanPoll,32,0x1F7B5F5D},
    {ButtonActionControl_IsDecided_addr,32,0xA618B24B}, {Actor_RequestDestroy_addr,32,0x10F29CAE},
    {ButtonCount,32,0x4425F2C6}, {ButtonText,32,0x2D79A8AC}, {ButtonKeys,32,0x22066718},
    {ButtonAttach,32,0x9D49DA41}, {ButtonSound,32,0x45758E96}, {ButtonShow,32,0x00790117},
    {DecideAnim,32,0xFE1D5120}, {0x002E08F8,32,0x8594A677},
    {0x002E0E44,32,0x8756FAED}, {0x002E0F10,32,0xE56EF54A}, {0x002CD9E8,32,0x6432BD1C},
    {ClearTouchSelection,32,0x3BFA244F}, {ClearAllTouches,32,0x616F5A1C},
    {ButtonActionControl_ClearDecided_addr,32,0x698ACE44}, {ButtonActionControl_GetDecidedIndex_addr,32,0x3A16EC23},
    {SsysMaLayoutNode_FindPane_addr,32,0x4B043E36}, {SsysMaLayoutNode_FindTextBox_addr,32,0xE0EA427B},
    {Layout_BindAnim_addr,32,0xACCF02C5}, {Layout_UnbindAnim_addr,32,0xA213F955},
    {UiAnim_SetFrame_addr,32,0xCB234E04}, {UiAnim_Step_addr,32,0x0233C102}, {UiAnim_IsFinished_addr,32,0x3C4C1D65},
    {nwlyt_TextBox_SetString_addr,32,0x911D0794}, {nwlyt_TextBox_AllocStringBuffer_0_addr,32,0xD816D012},
    {sead_ExpHeap_getFreeSize_addr,32,0xE416F30F}, {sead_ExpHeap_getMaxAllocatableSize_addr,32,0xD9151DAF},
    {ssys_ma_Allocator_Alloc_addr,32,0x0410C84D}, {ssys_ma_Allocator_Free_addr,32,0x0516D2C2},
    {RegisterModule,32,0x3C3BCA6C}, {CreateModules,32,0x8E7F7702}, {LoadModule,32,0x4920462F},
    {UnloadModule,32,0xB243A3EF}, {UnlinkModule,32,0xCA1BB0D7}, {DestroyModule,32,0x43BF340D},
};
struct Check { unsigned offset; std::uint32_t crc; };
constexpr Check ModuleChecks[] = {
    {Constructor,0xF327867E}, {0x1E88,0x01FC3ABF}, {ActorCalcAt,0xCACEA2B1},
    {0x24E8,0xC5BC5C02}, {FillAt,0xD67F1D1F}, {WaitAt,0xA69E6EB7},
    {NoWaitAt,0x719F2350}, {SetStateAt,0x9B50D913}, {LeaveAt,0xD9A740B9},
    {0xDD0,0xB3ACD25}, {0x6A5C,0x450A9531}, {0x2BEC,0xF6B1F94E},
    {RefreshAt,0x2DB4E1DD}, {ResetSelectionAt,0xA5CC09EE}, {0xEF8,0x00C37C82}, {0x25D0,0x0ABE173F},
};
static_assert(island_sessions::MaxSessions <= RowMax);
static_assert(ListOffset + FirstText + RowMax * FirstStride <= ListOffset + SecondText);
static_assert(ListOffset + SecondText + RowMax * SecondStride <= ListOffset + PeopleAt);
static_assert(ListOffset + PeopleAt + RowMax < ObjectBytes);
static_assert(SelectedAt + ListOffset == 0x1A84);

struct SessionState {
    detail::Rows rows;
    detail::Ticket ticket;
    detail::Confirmation pending;
    detail::FooterInput footer;
    Choice choice=Choice::None;
    Identity owner;
    Address module = 0, actorTable = 0, listTable = 0, manager = 0, scene = 0;
    std::uint8_t room = 0;
    std::uint32_t oldSelection = 0;
    std::uint8_t oldResult = 0;
    unsigned frames = 0;
    bool cancel = false, closing = false, requested = false;
    bool installed = false, failed = false, accepting = false, destroyRequested = false, bHeld = false, unknownActor = false;
    bool footerReady=false, borrowedDetail=false, refreshing=false;
};
SessionState state;
detail::Confirmation confirmed;
Choice confirmedChoice=Choice::None;
struct ModuleLoan {
    Address manager=0, node=0, scene=0, heap=0;
    std::uint8_t room=0;
    bool releasing=false;
};
ModuleLoan module_loan;
std::array<Address, ActorSlots + 2> actorCopy{};
std::array<Address, ListSlots + 2> listCopy{};
core::Signal ready, stopping;
Failure failure=Failure::None;

core::ActivityCount callbacks;
struct CallbackScope { CallbackScope(){callbacks.Enter();} ~CallbackScope(){callbacks.Leave();} };

// 終了時にもフレーム用の読み取りキャッシュを使わず、対象の領域を確かめる。
bool Area(Address address, std::size_t size, unsigned permissions, bool stationCode=false) {
    MemInfo info; PageInfo page;
    return address && R_SUCCEEDED(svcQueryMemory(&info, &page, address)) &&
        info.state != MEMSTATE_FREE && (info.perm & permissions) == permissions &&
        (!stationCode || detail::StationCodeAccess(info.perm & MEMPERM_READ, info.perm & MEMPERM_EXECUTE,
                                                  info.state == MEMSTATE_ALIASCODE)) &&
        address >= info.base_addr && address - info.base_addr <= info.size &&
        size <= info.size - (address - info.base_addr);
}
template<class T> bool Load(Address address, T &out) {
    if (!Area(address, sizeof(T), MEMPERM_READ)) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(out));
    return true;
}
template<class T> T Read(Address address) {
    T value{};
    Load(address,value);
    return value;
}
template<class T> bool Write(Address address, const T &value) {
    if (!Area(address,sizeof(value),MEMPERM_READ|MEMPERM_WRITE)) return false;
    std::memcpy(reinterpret_cast<void *>(address), &value, sizeof(value));
    return true;
}
bool Writable(Address at, std::size_t bytes) { return Area(at,bytes,MEMPERM_READ|MEMPERM_WRITE); }
#ifdef GOHAN_DEV
// 読み取りを共通化。32bit語で採取し、デバッガで個別のバイトを確認できる。
[[gnu::noinline]] void Capture(Address base,const unsigned *offsets,unsigned *dest,unsigned count) {
    for (unsigned i=0;i<count;++i) dest[i]=Read<unsigned>(base+offsets[i]);
}
void DebugHeap(unsigned kind,unsigned free,unsigned largest) {
    list_debug.heapKind=kind; list_debug.heapFree=free; list_debug.heapLargest=largest;
}
#endif
bool Fail(Failure f) {
    failure=f;
#ifdef GOHAN_DEV
    constexpr unsigned globals[]={StationImport,0x0094D63C,0x0094D640,g_ParentHeap_addr,
        g_BsMenuMgr_addr,g_MenuScreenListHead_addr,MenuTail,MenuId-3,vc_MENU_FLAGS_addr};
    constexpr unsigned ro[]={24,3048,3620}, file[]={280,232,288};
    list_debug.reason=unsigned(f);
    list_debug.roManager=Read<Address>(RoManager); list_debug.node=module_loan.node;
    Capture(0,globals,list_debug.globals,9);
    Capture(list_debug.roManager,ro,list_debug.ro,3);
    Capture(list_debug.node,file,list_debug.file,3);
    if (f==Failure::Matching) {
        auto *heap=reinterpret_cast<SeadExpHeapPrefix *>(list_debug.globals[3]);
        DebugHeap(4,0,0);
        if (Area(reinterpret_cast<Address>(heap),sizeof(SeadExpHeapPrefix),MEMPERM_READ) &&
            reinterpret_cast<Address>(heap->vptr)==vtbl_sead_ExpHeap_addr) {
            DebugHeap(4,CALL(sead_ExpHeap_getFreeSize)(heap),CALL(sead_ExpHeap_getMaxAllocatableSize)(heap,4));
        }
    }
    list_debug.profile=Read<std::uint16_t>(MenuProfiles+2*Menu);
    list_debug.actor=state.owner.actor;
    list_debug.actorInit=Read<unsigned>(state.owner.actor+76);
    list_debug.listInit=Read<unsigned>(state.owner.actor+ListOffset+SetupAt);
#endif
    return false;
}
Preparation PrepFail(Failure f) { Fail(f); return Preparation::Error; }

Address Module(bool verify) {
    const Address slot = Read<Address>(StationImport);
    if (slot == Unloaded || slot <= Constructor) return 0;
    const auto base = slot - Constructor;
    if (!verify) return base;
    for (const auto &check : ModuleChecks) {
        if (!Area(base + check.offset,16,MEMPERM_READ,true) ||
            core::Crc32({reinterpret_cast<const std::uint8_t *>(base+check.offset),16}) != check.crc) return 0;
    }
    return base;
}
Address Manager() { return Read<Address>(g_BsMenuMgr_addr); }
bool RoomStable() {
    return Manager() && Read<Address>(Scene) && Read<std::uint16_t>(RoomRequest)==0xFFFF &&
        Read<std::uint8_t>(NextRoom)==0xA5 && !Read<std::uint8_t>(0x0094A3C9) && !Read<std::uint8_t>(0x0094A3CF);
}
bool SameScene() {
    return RoomStable() && Read<std::uint8_t>(g_CurrentRoomId_addr)==state.room &&
        Read<Address>(Scene)==state.scene && Manager()==state.manager && Module(false)==state.module;
}
bool PoolNode(Address manager, Address node) {
    return node>=manager+40 && node<manager+40+3000 && (node-manager-40)%300==0 &&
        Writable(node,300);
}
Address RoMgr() {
    const auto m=Read<Address>(RoManager);
    return Writable(m,3624) && Read<std::uint8_t>(m+3620)==3 &&
        Read<unsigned>(m+24)<=10 && !Read<unsigned>(m+3048) ? m : 0;
}
bool IsStationNode(Address node) {
    const auto name=Read<Address>(node+240);
    return Read<Address>(node)==RoTable && Area(name,8,MEMPERM_READ) &&
        !std::memcmp(reinterpret_cast<const void *>(name),"Station",8);
}
// 純正の10個のpoolにある実体からだけ探す。リンク・件数が異常なら追加しない。
bool FindStation(Address manager, Address &node) {
    auto link=Read<Address>(manager+20);
    Address next=manager+16;
    const auto count=Read<unsigned>(manager+24);
    node=0;
    for (unsigned i=0;i<count;++i) {
        if (link<292 || !PoolNode(manager,link-292) || Read<Address>(link-292)!=RoTable ||
            Read<Address>(link)!=next) return false;
        auto candidate=link-292;
        if (IsStationNode(candidate)) {
            if (node) return false;
            node=candidate;
        }
        if (Read<std::uint8_t>(candidate+288)!=2 && candidate!=module_loan.node) return false;
        next=link;
        link=Read<Address>(link+4);
    }
    return link==manager+16 && Read<Address>(manager+16)==next;
}
bool LoanIdentity() {
    const auto manager=module_loan.manager, node=module_loan.node;
    return node && Read<Address>(RoManager)==manager && Writable(manager,3624) &&
        Read<Address>(Scene)==module_loan.scene && Read<Address>(DllHeap)==module_loan.heap &&
        Read<std::uint8_t>(g_CurrentRoomId_addr)==module_loan.room &&
        PoolNode(manager,node) && IsStationNode(node);
}
bool SameLoan() {
    if (!LoanIdentity() || RoMgr()!=module_loan.manager || !RoomStable()) return false;
    Address found=0;
    return FindStation(module_loan.manager,found) && found==module_loan.node;
}
bool ModuleRoom() {
    auto *heap=reinterpret_cast<SeadExpHeapPrefix *>(Read<Address>(DllHeap));
    if (!Area(reinterpret_cast<Address>(heap),sizeof(SeadExpHeapPrefix),MEMPERM_READ) ||
        reinterpret_cast<Address>(heap->vptr)!=vtbl_sead_ExpHeap_addr) return false;
    // CRO本体 0x15000、データとBSS 0x260、整列と管理用の余裕。
    const auto free=CALL(sead_ExpHeap_getFreeSize)(heap), largest=CALL(sead_ExpHeap_getMaxAllocatableSize)(heap,4096);
#ifdef GOHAN_DEV
    DebugHeap(3,free,largest);
#endif
    return free>=0x18000 && largest>=0x15000;
}
bool RequestModule() {
    const auto mgr=RoMgr();
    Address found=0;
    const auto pending=Read<Address>(mgr+3052);
    if (!mgr || Read<unsigned>(mgr+24)>=10 || Read<unsigned>(mgr+36)!=10 ||
        Read<unsigned>(mgr+3060)!=10 || !PoolNode(mgr,Read<Address>(mgr+28)) ||
        pending<mgr+3064 || pending>=mgr+3064+520 || (pending-mgr-3064)%52 ||
        !FindStation(mgr,found) || found) return Fail(Failure::Registry);
    if (!ModuleRoom()) return Fail(Failure::Heap);
    const Address name[]={SafeString,reinterpret_cast<Address>("Station")};
    if (!reinterpret_cast<bool (*)(Address,const Address *)>(RegisterModule)(mgr,name)) return Fail(Failure::Registry);
    reinterpret_cast<void (*)(Address)>(CreateModules)(mgr);
    // 新しいノードだけ state1。FindStation は通常の読み込み済みだけを通すため、
    // 追加先の純正先頭を照合し、所有を設定してから一覧全体を再確認する。
    const auto head=Read<Address>(mgr+16);
    if (head<292 || !PoolNode(mgr,head-292) || !IsStationNode(head-292) ||
        Read<std::uint8_t>(head-292+288)!=1) return Fail(Failure::Registry);
    module_loan={mgr,head-292,Read<Address>(Scene),Read<Address>(DllHeap),Read<std::uint8_t>(g_CurrentRoomId_addr)};
    return SameLoan() || Fail(Failure::Registry);
}
Identity Process(Address self, unsigned expected=0) {
    std::uint32_t serial = 0;
    std::uint16_t profile = 0;
    const Address mgr = Read<Address>(g_BaseMgr_addr);
    if (!self || !memory::IsHeapPointer(self) || !mgr || !Load(self+4,serial) ||
        !Load(self+12,profile) || (expected && profile != expected) ||
        Read<Address>(mgr + detail::ProcessSlot(serial)*20) != self) return {};
    return {self,serial};
}
Identity Actor(Address self) { return Process(self,Profile); }
bool Owned() { return detail::Same(state.owner,Actor(state.owner.actor)); }
// 純正PollOpenは画面一覧の末尾があればそのactor、なければメニュー管理者
// を親にする。この機能は一覧が空のときだけ開く。
Address ProfileParent() {
    const auto parent=Manager();
#ifdef GOHAN_DEV
    list_debug.parent=parent;
#endif
    std::uint8_t phase, destroying;
    std::uint16_t profile;
    return Process(parent).actor && Load(parent+12,profile) &&
        Load(parent+14,phase) && Load(parent+15,destroying) &&
        detail::CanParentMenu(profile,phase,destroying) ? parent : 0;
}
// OpenById は生成済みでも破棄予約があると0を返す。要求前に同profileが
// 存在しないことを確認し、失敗時も自分の生成した個体の寿命を見届ける。
bool FindProfile(Address &found) {
    const auto m=Read<Address>(g_BaseMgr_addr);
    found=0;
    if (!Area(m,1024*20,MEMPERM_READ)) return false;
    for (unsigned i=0;i<1024;++i) {
        Address self;
        std::memcpy(&self,reinterpret_cast<const void *>(m+i*20),sizeof(self));
        if (self && Actor(self).actor) {
            if (found && found!=self) { found=0; return false; }
            found=self;
        }
    }
    return true;
}
bool IsOpenRequest() {
    return Read<std::uint8_t>(MenuId) == Menu && Read<std::uint8_t>(g_MenuOpenState_addr) == 2;
}
Address ActorTable() { return reinterpret_cast<Address>(actorCopy.data()+2); }
Address ListTable() { return reinterpret_cast<Address>(listCopy.data()+2); }
bool TablesLive() {
    auto self = state.owner.actor;
    return Owned() && Read<Address>(self) == ActorTable() && Read<Address>(self+ListOffset) == ListTable();
}
bool RestoreTables() {
    if (!state.installed) return true;
    if (!Owned()) { state.installed=false; return true; }
    const auto self=state.owner.actor;
    Address actorTable=0, listTable=0;
    if (!Load(self,actorTable) || !Load(self+ListOffset,listTable)) return false;
    if (detail::RestoreSlot(state.owner,Actor(self),listTable,ListTable()) &&
        !Write(self+ListOffset,state.listTable)) return false;
    if (detail::RestoreSlot(state.owner,Actor(self),actorTable,ActorTable()) &&
        !Write(self,state.actorTable)) return false;
    if (!Load(self,actorTable) || !Load(self+ListOffset,listTable) ||
        actorTable==ActorTable() || listTable==ListTable()) return false;
    state.installed=false;
    return true;
}
void ClearResult() {
    if (!Owned()) return;
    Write(state.owner.actor+ResultAccepted,std::uint8_t(0));
    Write(state.owner.actor+ResultIndex,std::int32_t(-1));
}
bool Destroy(bool stopped) {
    if (!stopped && !stopping.Get() && !state.cancel && failure==Failure::None) Fail(Failure::Install);
    confirmed.Clear(); confirmedChoice=Choice::None; state.choice=Choice::None; state.pending.Clear(); state.ticket.Invalidate();
    if (!Owned()) { state.installed=false; return true; }
    const auto self=state.owner.actor;
    ClearResult();
    // 元の表へ戻す前に、閲覧待ちの詳細・更新を純正の無処理へ置き、
    // ゲームのプロセスが先に破棄予約を見るようにする。
    if (Read<Address>(self+MainState)==state.module+WaitAt &&
        !Write(self+MainState,state.module+NoWaitAt)) return false;
    if (!state.destroyRequested) {
        if (stopped || !SameScene()) {
            // この画面に別のプロセスは生成されない。終了中はゲームの関数を呼ばない。
            auto phase=Read<std::uint8_t>(self+14);
            if (phase!=2 && !Write(self+15,std::uint8_t(1))) return false;
        } else reinterpret_cast<void (*)(void *)>(Actor_RequestDestroy_addr)(reinterpret_cast<void *>(self));
        if (Owned() && !Read<std::uint8_t>(self+15) && Read<std::uint8_t>(self+14)!=2) return false;
        state.destroyRequested=true;
    }
    state.accepting=false;
    state.closing=true;
    return RestoreTables();
}
enum class NativeScreen { Other, Pending, Gone };
NativeScreen ScreenState() {
    if (Manager()!=state.manager || Read<Address>(Scene)!=state.scene) return NativeScreen::Other;
    Address head,tail;
    std::uint8_t open,menu;
    if (state.unknownActor || !Load(g_MenuScreenListHead_addr,head) || !Load(MenuTail,tail) ||
        !Load(g_MenuOpenState_addr,open) || !Load(MenuId,menu)) return NativeScreen::Pending;
    if (menu!=Menu) return NativeScreen::Other;
    return detail::WaitForNative(true,head||tail,open) ? NativeScreen::Pending : NativeScreen::Gone;
}
bool Finish() {
    const auto screen=ScreenState();
    if (screen==NativeScreen::Pending || !RestoreTables()) return false;
    // 自分の要求の取り消しだけを戻し、別の画面の結果は変えない。
    if (screen==NativeScreen::Gone && SameScene()) {
        const auto result = Read<std::uint8_t>(g_MenuInputResult_addr);
        if (result == 0 || result == 2) {
            island_sessions::Session selected;
            // 一覧が完全に戻り、通常の村訪問の決定値が出ていないことも確かめる。
            if (detail::ConfirmRetired(true,true,state.closing,state.cancel,state.failed,stopping.Get(),
                      result,Read<std::uint32_t>(SelectedResult))) {
                if (state.pending.Take(selected)) confirmed.Publish(selected);
                else confirmedChoice=state.choice;
            }
            Write(g_MenuInputResult_addr,state.oldResult);
            if (Read<std::uint32_t>(SelectedResult) == 0xFFFFFFFFu) Write(SelectedResult,state.oldSelection);
        }
    }
    state={};
    return true;
}
bool TextRecord(Address address, unsigned cap) {
    // 構築済みのWordPtrが自己的な末尾配列を参照していることを確かめる。
    // WordPtrの+8は容量であり現在長ではない。純正の読取関数は+4を返し、
    // 文字列描画側は終端を読む。型・バッファ・容量を変えず末尾だけ書き換える。
    return Read<Address>(address+4) == address+TextData && Read<std::uint8_t>(address+12)==4 &&
        Read<unsigned>(address+8) == cap && Writable(address+TextData,cap*sizeof(char16_t));
}
bool Fill(void *object) {
    CallbackScope scope;
    const auto list = reinterpret_cast<Address>(object);
    if (!TablesLive() || list != state.owner.actor+ListOffset || !SameScene() || stopping.Get()) return false;
    const auto rows = state.rows.count;
    for (unsigned i=0;i<rows;++i) {
        const Address id = list + FirstText + i*FirstStride, pop = list+SecondText+i*SecondStride;
        if (!TextRecord(id,22) || !TextRecord(pop,20) || !Writable(list+PeopleAt+i,1)) {
            state.failed = true; return false;
        }
    }
    for (unsigned i=0;i<rows;++i) {
        const auto row=detail::MakeRow(state.rows.values[i]);
        Write(list+FirstText+i*FirstStride+TextData,row.id);
        Write(list+SecondText+i*SecondStride+TextData,row.population);
        Write(list+PeopleAt+i,row.people);
    }
    // 行の提供元はこの専用コピーだけ。純正の村検索結果へは触れない。
    return Write(list+CountAt,std::uint32_t(rows));
}
bool RestoreDetailButton(Address self);
bool BeginLeave(Address self) {
    if (!RestoreDetailButton(self)) return false;
    const Address table = Read<Address>(state.module+Descriptor);
    const Address calc = Read<Address>(table+0x40);
    const auto adjustment = Read<std::uint32_t>(table+0x44);
    if (calc != state.module+LeaveAt || adjustment) return false;
    ClearResult();
    state.closing=true; state.accepting=false; state.frames=0;
    reinterpret_cast<void (*)(void *,Address,std::uint32_t)>(state.module+SetStateAt)(
        reinterpret_cast<void *>(self+40),calc,adjustment);
    return true;
}
// 詳細の純正レイアウトは一覧個体の中に既に構築されている。
// 通常の詳細生成は村データや通信に触れるため呼ばず、同じ部品の入退場と共通ボタンだけ借りる。
SsysMaLayoutNode *TicketLayout(Address self) { return reinterpret_cast<SsysMaLayoutNode *>(self+DetailLayout); }
UiAnim *TicketAnim(Address self, unsigned offset) { return reinterpret_cast<UiAnim *>(self+offset); }
void *Control(Address self, unsigned offset) { return reinterpret_cast<void *>(self+offset); }
NwLytPane *Pane(Address self, const char *name) {
    auto *pane=CALL(SsysMaLayoutNode_FindPane)(TicketLayout(self),name);
    return Writable(reinterpret_cast<Address>(pane),sizeof(NwLytPane)) ? pane : nullptr;
}
bool Visible(Address self, const char *name, bool visible) {
    auto *pane=Pane(self,name);
    if (!pane) return false;
    pane->flags=std::uint8_t((pane->flags & ~1u) | unsigned(visible));
    return true;
}
bool TextHeapRoom() {
    // TextBox の文字バッチは別の大域アロケータを通るので、その実ヒープを測る。
    auto *allocator=Read<SsysMaAllocator *>(g_LayoutAllocator_addr);
    if (!Area(reinterpret_cast<Address>(allocator),sizeof(SsysMaAllocator),MEMPERM_READ)) return false;
    const auto table=reinterpret_cast<Address>(allocator->vptr);
    if (Read<Address>(table+8)!=ssys_ma_Allocator_Alloc_addr || Read<Address>(table+12)!=ssys_ma_Allocator_Free_addr) return false;
    auto *heap=allocator->heap;
    if (!Area(reinterpret_cast<Address>(heap),sizeof(SeadExpHeapPrefix),MEMPERM_READ) ||
        reinterpret_cast<Address>(heap->vptr)!=vtbl_sead_ExpHeap_addr) return false;
    // 固定38字分の通常バッチは16KiB未満。共通ボタンの文字と管理・整列の分を含め64KiBを確認する。
    return CALL(sead_ExpHeap_getFreeSize)(heap)>=0x10000 && CALL(sead_ExpHeap_getMaxAllocatableSize)(heap,16)>=0x3000;
}
bool Box(Address self, const char *name, std::u16string_view value, unsigned capacity) {
    auto *box=CALL(SsysMaLayoutNode_FindTextBox)(TicketLayout(self),name);
    if (!Writable(reinterpret_cast<Address>(box),sizeof(NwLytTextBox)) || !box->font || value.size()>capacity || capacity>16) return false;
    if (!box->string || box->string_buffer_bytes < 2*(capacity+1)) {
        // 未使用の詳細欄は文字領域を持たない。通常のCPUコピー用バッチを固定容量で作る。
        // 純正の破棄に任せる。別のデバイスメモリやプラグインの動的領域は使わない。
        CALL(nwlyt_TextBox_AllocStringBuffer_0)(box,capacity,0);
    }
    if (box->string_buffer_bytes < 2*(capacity+1) || !Writable(reinterpret_cast<Address>(box->string),box->string_buffer_bytes) ||
        !Area(reinterpret_cast<Address>(box->batch),sizeof(NwFontTextBatchPrefix),MEMPERM_READ) || box->batch->max_chars<capacity) return false;
    return CALL(nwlyt_TextBox_SetString)(box,reinterpret_cast<const std::uint16_t *>(value.data()),0,unsigned(value.size()))==value.size();
}
void ClearButton(void *control) {
    reinterpret_cast<void (*)(void *)>(ClearTouchSelection)(control);
    reinterpret_cast<void (*)(void *)>(ClearAllTouches)(control);
    CALL(ButtonActionControl_ClearDecided)(control);
}
bool DisableButton(Address self, bool disabled) {
    const auto at=self+DetailButton+ButtonDisabled;
    const auto flags=Read<std::uint32_t>(at);
    return Write(at,disabled ? flags|8u : flags&~8u);
}
int Decided(Address self, unsigned offset) {
    auto *control=Control(self,offset);
    return CALL(ButtonActionControl_IsDecided)(control) ? CALL(ButtonActionControl_GetDecidedIndex)(control) : -1;
}
bool Deciding(Address self, unsigned offset) {
    const auto control=self+offset;
    return Decided(self,offset)>=0 ||
        (Read<Address>(control+0xB8)==DecideAnim && !Read<unsigned>(control+0xBC));
}
Address ButtonArray(Address self, unsigned offset) {
    if (Read<unsigned>(self+offset+ButtonNodeCount)!=2) return 0;
    const Address array=Read<Address>(self+offset+ButtonNodes);
    return array==self+offset+0x118 && Writable(array,2*DetailNodeBytes) ? array : 0;
}
bool LabelRecord(Address node) {
    return Read<Address>(node+ButtonWord)==0x00903F44 && TextRecord(node+ButtonWord,16);
}
bool Label(Address node, std::u16string_view value) {
    std::array<char16_t,16> text{};
    std::copy(value.begin(),value.end(),text.begin());
    return Write(node+ButtonWord+TextData,text);
}
void AttachButtons(void *control, NwLytPane *left, NwLytPane *right) {
    reinterpret_cast<void (*)(void *,NwLytPane *,NwLytPane *)>(ButtonAttach)(control,left,right);
}
bool RestoreDetailButton(Address self) {
    if (!state.borrowedDetail) return true;
    auto *button=Control(self,DetailButton);
    auto *no=Pane(self,"N_cmn_pos_no_00"), *ok=Pane(self,"N_cmn_pos_ok_00");
    if (!ButtonArray(self,DetailButton) || !no || !ok || !DisableButton(self,true)) return false;
    ClearButton(button);
    // Attach2は前の親からボタンpaneを外してから付ける。同じノードを二重登録しない。
    AttachButtons(button,no,ok);
    if (!Write(self+DetailButton+12,self+DetailLayout)) return false;
    reinterpret_cast<void (*)(void *,unsigned)>(ButtonCount)(button,2);
    reinterpret_cast<void (*)(void *,int,int,const char *)>(ButtonText)(button,0x4C,0xC4,"SYS_2D_UI");
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonKeys)(button,0,1);
    state.borrowedDetail=false; state.footerReady=false; state.footer.Reset(true);
    return true;
}
bool SetupFooter(Address self, bool touching) {
    const auto common=ButtonArray(self,CommonButton), extra=ButtonArray(self,DetailButton);
    auto *layout=reinterpret_cast<SsysMaLayoutNode *>(self+ListLayout);
    auto *left=CALL(SsysMaLayoutNode_FindPane)(layout,"N_cmnbtn_posL");
    auto *mid=CALL(SsysMaLayoutNode_FindPane)(layout,"N_cmnbtn_pos");
    auto *right=CALL(SsysMaLayoutNode_FindPane)(layout,"N_cmnbtn_posR");
    if (!common || !extra || common==extra || !Pane(self,"N_cmn_pos_no_00") || !Pane(self,"N_cmn_pos_ok_00") ||
        !Writable(reinterpret_cast<Address>(left),sizeof(NwLytPane)) ||
        !Writable(reinterpret_cast<Address>(mid),sizeof(NwLytPane)) ||
        !Writable(reinterpret_cast<Address>(right),sizeof(NwLytPane)) ||
        left==mid || mid==right || left==right ||
        Read<Address>(self+CommonButton+12)!=self+ListLayout ||
        Read<Address>(self+DetailButton+12)!=self+DetailLayout ||
        !LabelRecord(common) || !LabelRecord(common+DetailNodeBytes) || !LabelRecord(extra+DetailNodeBytes)) {
        // 実体の形が合わない時は変更前の一覧だけを使う。借用した後の異常は安全退場。
        state.footerReady=true; state.footer.Reset(touching);
        return true;
    }
    // 純正2ノードのまま使用する。文字固定バッファをすべて確かめてから設定する。
    if (!Label(common,u"やめる") || !Label(common+DetailNodeBytes,u"新規") ||
        !Label(extra+DetailNodeBytes,u"検索")) return false;
    // 純正アンカー間隔99、ボタン幅128・hit幅116。表示と判定の同一親だけを縮める。
    for (auto *pane : {left,mid,right})
        if (!Write(reinterpret_cast<Address>(&pane->scale[0]),0.72f)) return false;
    auto *main=Control(self,CommonButton), *add=Control(self,DetailButton);
    ClearButton(main); ClearButton(add);
    reinterpret_cast<void (*)(void *,unsigned)>(ButtonCount)(main,2);
    AttachButtons(main,left,mid);
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonKeys)(main,0,1);
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonSound)(main,0x01000392,0x0100038F);
    // Detailの純正第2ノードをその制御内のまま、一覧のRアンカーに一時借用する。
    state.borrowedDetail=true;
    if (!Write(self+DetailButton+12,self+ListLayout)) return false;
    reinterpret_cast<void (*)(void *,unsigned)>(ButtonCount)(add,1);
    AttachButtons(add,nullptr,right);
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonKeys)(add,0,1);
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonSound)(add,0x01000392,0x0100038F);
    reinterpret_cast<void (*)(void *)>(ButtonShow)(main);
    reinterpret_cast<void (*)(void *)>(ButtonShow)(add);
    if (!DisableButton(self,false)) return false;
    state.footerReady=true; state.footer.Reset(touching);
    return true;
}
bool Neutral(const InputSnapshot &snapshot) {
    return !snapshot.buttons && !snapshot.touching &&
        snapshot.slide_x>-0.15f && snapshot.slide_x<0.15f && snapshot.slide_y>-0.15f && snapshot.slide_y<0.15f;
}
bool RefreshIdle() {
    const auto self=state.owner.actor;
    if (callbacks.Get()!=0 || !TablesLive() || !SameScene() || stopping.Get() ||
        state.failed || state.cancel || state.closing || !state.footerReady || !matching::Available()) return false;
    const auto list=self+ListOffset;
    const bool browsing=state.ticket.phase==TicketPhase::List &&
        Read<Address>(self+MainState)==state.module+WaitAt && !Read<unsigned>(self+MainAdjust);
    return detail::CanRefresh(true,browsing,state.accepting,Neutral(ReadInputSnapshot()),
        Read<std::int32_t>(list+SelectedAt)==-1,
        !Deciding(self,CommonButton) && !Deciding(self,DetailButton) && !Deciding(list,RowControl));
}
void BindTicket(Address self, unsigned offset) {
    auto *anim=TicketAnim(self,offset);
    CALL(Layout_BindAnim)(TicketLayout(self),anim);
    CALL(UiAnim_SetFrame)(anim,0.f);
}
bool AnimDone(Address self, unsigned offset) {
    auto *anim=TicketAnim(self,offset);
    if (!CALL(UiAnim_IsFinished)(anim)) { CALL(UiAnim_Step)(anim); return false; }
    CALL(Layout_UnbindAnim)(TicketLayout(self),anim);
    return true;
}
bool BeginTicket(Address self, int index) {
    if (!state.ticket.Select(state.rows,index) || !RestoreDetailButton(self)) return false;
    if (!TextHeapRoom()) return false;
    const auto text=detail::MakeTicket(state.ticket.chosen);
    auto *no=Pane(self,"N_cmn_pos_no_00"), *ok=Pane(self,"N_cmn_pos_ok_00");
    if (!no || !ok || !Box(self,"T_place_00",text.title.data(),12) || !Box(self,"T_menu_00",u"人数",2) ||
        !Box(self,"T_name_00",text.population.data(),7) || !Box(self,"T_guest_00",detail::NamesUnavailable,8) ||
        !Box(self,"T_menu_01",u"受付",2) || !Box(self,"T_name_01",text.reception.data(),3) ||
        !Box(self,"T_menu_02",u"参加",2) || !Box(self,"T_name_02",text.canJoin ? u"可" : u"不可",2) ||
        !Visible(self,"T_place_00_W",false) || !Visible(self,"T_guest_00_W",false) ||
        !Visible(self,"N_list_win_Full",false)) return false;
    auto *button=Control(self,DetailButton);
    // 構築済みの純正2ボタンだけを変更する。0x518バイトのノード2個が必要。
    if (Read<unsigned>(self+DetailButton+0x10C)!=2 ||
        !Writable(Read<Address>(self+DetailButton+0x108),2*0x518)) return false;
    // 通常の詳細と同じ2個のボタン。参加不可なら、通常の満員画面と同じく1個に絞る。
    reinterpret_cast<void (*)(void *,unsigned)>(ButtonCount)(button,text.canJoin ? 2 : 1);
    ClearButton(button);
    reinterpret_cast<void (*)(void *,int,int,const char *)>(ButtonText)(button,text.canJoin ? 0x4C : -1,text.canJoin ? 0xC4 : 0x4C,"SYS_2D_UI");
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonKeys)(button,text.canJoin ? 0 : 2,text.canJoin ? 1 : 0);
    reinterpret_cast<void (*)(void *,NwLytPane *,NwLytPane *)>(ButtonAttach)(button,text.canJoin ? no : nullptr,text.canJoin ? ok : no);
    reinterpret_cast<void (*)(void *,unsigned,unsigned)>(ButtonSound)(button,0x01000392,0x0100038F);
    if (!DisableButton(self,true) || !Write(self+ListLocked,std::uint8_t(1)) ||
        !Write(self+ResultIndex,std::int32_t(index)) || !Write(self+ResultAccepted,std::uint8_t(0))) return false;
    ClearButton(Control(self,CommonButton));
    reinterpret_cast<void (*)(void *)>(ButtonShow)(button);
    if (!Visible(self,"N_list_win_OK",true) || !Write(self+DetailShown,std::uint8_t(1))) return false;
    BindTicket(self,DetailEnter);
    state.accepting=false;
    return true;
}
bool StepTicket(Address self, const InputSnapshot &snapshot, bool freshB) {
    auto *button=Control(self,DetailButton);
    state.accepting=false;
    if (!Write(self+DetailShown,std::uint8_t(1)) || !Write(self+BackgroundShown,std::uint8_t(1))) return false;
    if (state.cancel) state.ticket.Invalidate();
    switch (state.ticket.phase) {
    case TicketPhase::Entering:
        if (AnimDone(self,DetailEnter)) {
            state.ticket.Entered();
            ClearButton(button);
        }
        return true;
    case TicketPhase::Detail: {
        const bool neutral=!(snapshot.buttons & (input::A|input::B)) && !snapshot.touching;
        const int decided=CALL(ButtonActionControl_IsDecided)(button) ? CALL(ButtonActionControl_GetDecidedIndex)(button) : -1;
        const bool gesture=(snapshot.buttons & input::A) || snapshot.touching;
        const auto action=state.ticket.Input(neutral,freshB,gesture,decided,state.cancel);
        switch (action) {
        case TicketAction::Wait:
            if (!state.ticket.armed || decided>=0) ClearButton(button);
            else state.accepting=true;
            return true;
        case TicketAction::Arm:
            ClearButton(button);
            state.accepting=true;
            return DisableButton(self,false);
        case TicketAction::Cancel: case TicketAction::Confirm:
            if (!DisableButton(self,true)) return false;
            BindTicket(self,DetailLeave);
            return true;
        }
        return false;
    }
    case TicketPhase::Leaving: {
        if (!AnimDone(self,DetailLeave)) return true;
        if (!Visible(self,"N_list_win_OK",false) || !Write(self+DetailShown,std::uint8_t(0))) return false;
        ClearButton(button);
        // 純正の初期化済み一覧だけをリセットする。選択を外し、行の再決定を可能にする。
        reinterpret_cast<void (*)(void *)>(state.module+ResetSelectionAt)(reinterpret_cast<void *>(self));
        island_sessions::Session selected;
        const bool join=state.ticket.Departed(selected);
        ClearResult();
        if (state.cancel || join) {
            if (!BeginLeave(self)) return false;
            if (join && !state.cancel) state.pending.Publish(selected);
        }
        return true;
    }
    case TicketPhase::List: return false;
    }
    return false;
}
bool MustDestroy() {
    if (stopping.Get()) return true;
    const auto f=state.failed?Failure::Install:!SameScene()?Failure::Scene:
        !matching::Available()?Failure::Matching:Failure::None;
    if (f==Failure::None) return false;
    if (!state.cancel && failure==Failure::None) Fail(f);
    return true;
}
int Calc(void *object) {
    CallbackScope scope;
    const Address self = reinterpret_cast<Address>(object);
    if (!TablesLive() || self != state.owner.actor) return 2;
    if (MustDestroy()) { Destroy(false); return 2; }
    const auto local = state.module;
    const bool wait = Read<Address>(self+MainState) == local+WaitAt && !Read<std::uint32_t>(self+MainAdjust);
    if (state.borrowedDetail && !DisableButton(self,!wait || state.refreshing || state.closing ||
        Deciding(self+ListOffset,RowControl))) { Destroy(false); return 2; }
    // 純正の閲覧待ちは「選択→村詳細」「更新→ネット検索」を行う。この個体だけその
    // 呼出を同じモジュールの何もしない関数に置き換え、前後のスクロール・ボタン更新を使う。
    if (wait && !Write(self+MainState,local+NoWaitAt)) { Destroy(false); return 2; }
    const int result = reinterpret_cast<int (*)(void *)>(local+ActorCalcAt)(object);
    if (!TablesLive() || !SameScene()) { state.accepting=false; return result; }
    if (wait && Read<Address>(self+MainState) == local+NoWaitAt &&
        !Write(self+MainState,local+WaitAt)) { Destroy(false); return result; }
    const bool waiting = Read<Address>(self+MainState)==local+WaitAt && !Read<std::uint32_t>(self+MainAdjust);
    // 一覧の決定はこの個体の詳細画面だけへ渡し、通常の村情報と通信処理は呼ばない。
    const auto snapshot=ReadInputSnapshot();
    const bool b=(snapshot.buttons & input::B)!=0;
    const bool freshB=state.accepting && b && !state.bHeld;
    state.bHeld=b;
    if (state.ticket.phase!=TicketPhase::List) {
        if (!waiting || !StepTicket(self,snapshot,freshB)) Destroy(false);
        return result;
    }
    if (!waiting) { state.accepting=false; return result; }
    if (!state.footerReady) {
        if (!SetupFooter(self,snapshot.touching)) { Destroy(false); return result; }
        state.accepting=false;
    }
    state.footer.Touch(snapshot.touching,snapshot.touch_x,snapshot.touch_y);
    const int raw=Decided(self,CommonButton);
    const int common=state.borrowedDetail ? raw : (raw>=0 ? 0 : -1);
    const int extra=state.borrowedDetail ? Decided(self,DetailButton) : -1;
    using detail::Footer;
    const auto footer=state.footer.Decide(state.cancel||freshB,state.accepting,state.refreshing,common,extra);
    if (footer!=Footer::None) {
        Write(self+BackgroundShown,std::uint8_t(1));
        const Choice choice=footer==Footer::New ? Choice::New : footer==Footer::Search ? Choice::Search : Choice::None;
        if (!BeginLeave(self)) Destroy(false);
        else state.choice=choice;
        return result;
    }
    Write(self+BackgroundShown,std::uint8_t(1));
    std::int32_t index=-1;
    if (!Load(self+ListOffset+SelectedAt,index)) { Destroy(false); return result; }
    if (!state.refreshing && state.accepting && index>=0 && std::size_t(index)<state.rows.count) {
        if (!BeginTicket(self,index)) Destroy(false);
    } else {
        // 更新中の古い行・前画面の決定・範囲外を決してチケットへ渡さない。
        if (index!=-1) reinterpret_cast<void (*)(void *)>(state.module+ResetSelectionAt)(reinterpret_cast<void *>(self));
        if (common>=0 || extra>=0) {
            if (common>=0) ClearButton(Control(self,CommonButton));
            if (extra>=0) ClearButton(Control(self,DetailButton));
            state.footer.Reset(snapshot.touching);
        } else if (!snapshot.touching && !Deciding(self,CommonButton) && !Deciding(self,DetailButton)) {
            state.footer.Reset(false);
        }
        ClearResult();
        state.accepting=true;
    }
    return result;
}
bool Install(Address self) {
    if (!Owned() || !SameScene() || !Writable(self,ObjectBytes)) return false;
    const auto list = self+ListOffset;
    state.actorTable=Read<Address>(state.module+ActorTableAt);
    state.listTable=Read<Address>(state.module+ListTableAt);
    // 画面の生成初期だけ差し替える。すでに普通の村一覧を構築した画面は採らない。
    if (Read<std::uint8_t>(self+36) != Menu || Read<unsigned>(self+76)>4 || Read<unsigned>(list+SetupAt)>1 ||
        Read<Address>(self)!=state.actorTable || Read<Address>(list)!=state.listTable ||
        !Area(state.actorTable-8,actorCopy.size()*sizeof(Address),MEMPERM_READ) ||
        !Area(state.listTable-8,listCopy.size()*sizeof(Address),MEMPERM_READ) ||
        Read<Address>(state.actorTable+ActorCalcSlot*4)!=state.module+ActorCalcAt ||
        Read<Address>(state.actorTable)!=state.module+0x6A5C ||
        Read<Address>(state.listTable+FillSlot*4)!=state.module+FillAt) return false;
    std::memcpy(actorCopy.data(),reinterpret_cast<const void *>(state.actorTable-8),sizeof(actorCopy));
    std::memcpy(listCopy.data(),reinterpret_cast<const void *>(state.listTable-8),sizeof(listCopy));
    actorCopy[ActorCalcSlot+2]=reinterpret_cast<Address>(&Calc);
    listCopy[FillSlot+2]=reinterpret_cast<Address>(&Fill);
    state.installed=true;
    if (Write(list,ListTable()) && Write(self,ActorTable())) return true;
    RestoreTables(); return false;
}
bool HeapRoom(heap::Kind kind, unsigned total, unsigned contiguous, int alignment=4) {
    const auto room=heap::Measure(kind,alignment);
#ifdef GOHAN_DEV
    DebugHeap(unsigned(kind),room.free_bytes,room.contiguous_bytes);
#endif
    return room.Allows(total,contiguous);
}
bool RoomReady() {
    return RoomStable() && Module(true) && matching::Available() &&
        Read<std::uint16_t>(MenuProfiles+2*Menu)==Profile;
}
} // namespace

bool Wire() {
    ready.Set(VerifyNative(StaticChecks) && matching::Wire());
    stopping.Set(false);
    return ready.Get();
}
Failure LastFailure() { return failure; }
bool Available() {
    return ready.Get() && !stopping.Get() && RoomReady();
}
bool CanPrepare() {
    return ready.Get() && !stopping.Get() && !module_loan.releasing && RoomStable();
}
Preparation Prepare() {
    failure=Failure::None;
    if (!CanPrepare()) return PrepFail(Failure::Scene);
    if (module_loan.node && !SameLoan()) return PrepFail(Failure::Registry);
    // 既に純正ロード済みなら借用だけ。MatchingList の準備とは区別する。
    if (!module_loan.node && !Module(false)) {
        if (Read<std::uint8_t>(g_CurrentRoomId_addr)==Station) return PrepFail(Failure::Relocation);
        if (!RequestModule()) return Preparation::Error;
    }
    if (module_loan.node) {
        const auto node=module_loan.node;
        auto file=Read<std::uint8_t>(node+232);
        if (file==6) return PrepFail(Failure::Load);
        if (Read<std::uint8_t>(node+288)!=2) {
            const Address name[]={SafeString,reinterpret_cast<Address>("ModuleStation.cro")};
            // 非同期FileResはpathを個体内へコピーする。完了通知には失敗も含まれる。
            if (!reinterpret_cast<bool (*)(Address,const Address *,Address,unsigned)>(LoadModule)(
                    node,name,module_loan.heap,4096)) return Preparation::Waiting;
            file=Read<std::uint8_t>(node+232);
        }
        core::AcquireFence();
        const auto header=Read<Address>(node+280);
        const auto status=detail::AfterLoad(file,header,Read<Address>(header+0xB0),Module(false));
        if (status==detail::LoadResult::FileError) return PrepFail(Failure::Load);
        if (status==detail::LoadResult::RelocationError) return PrepFail(Failure::Relocation);
        if (status!=detail::LoadResult::Ready || !Write(node+288,std::uint8_t(2))) return PrepFail(Failure::Load);
    }
    if (!Module(true)) return PrepFail(Failure::Relocation);
    if (Read<std::uint16_t>(MenuProfiles+2*Menu)!=Profile) return PrepFail(Failure::Profile);
    if (!matching::Prepare() || !matching::Available()) return PrepFail(Failure::Matching);
    return Preparation::Ready;
}
bool ReleaseModule() {
    if (Busy() || !matching::Release()) return false;
    if (!module_loan.node) return true;
    module_loan.releasing=true;
    // 実際の場面/読み込み段階の交代は純正DLL管理が引き取る。要求が一瞬出ただけで
    // 同じ場面が続く時は所有を捨てず、触れる状態になるまで保留する。
    if (!LoanIdentity() || Read<std::uint8_t>(module_loan.manager+3620)!=3) {
        module_loan={}; return true;
    }
    if (!SameLoan()) return false;
    const auto manager=module_loan.manager,node=module_loan.node;
    if (!reinterpret_cast<bool (*)(Address)>(UnloadModule)(node)) return false;
    if (Read<std::uint8_t>(node+232) || !SameLoan() || Read<Address>(node+280)) return false;
    // 純正DLL managerが行う1ノードの返却。ほかのmoduleの状態とmanagerの段階は変えない。
    reinterpret_cast<void (*)(Address)>(UnlinkModule)(node+292);
    Write(manager+24,Read<unsigned>(manager+24)-1);
    reinterpret_cast<void (*)(Address)>(DestroyModule)(node);
    Write(node,Read<Address>(manager+28));
    Write(manager+28,node);
    module_loan={};
    return true;
}
bool Start(std::span<const island_sessions::Session> sessions) {
    failure=Failure::None;
    if (!ready.Get() || stopping.Get() || !RoomStable()) return Fail(Failure::Scene);
    if (!matching::Available()) return Fail(Failure::Matching);
    if (Busy() || Read<std::uint8_t>(g_MenuOpenState_addr)!=1 || Read<Address>(g_MenuScreenListHead_addr) ||
        Read<Address>(MenuTail) || !(Read<std::uint32_t>(vc_MENU_FLAGS_addr)&MenuFlags_MapOutDone) ||
        reinterpret_cast<bool (*)()>(CanPoll)()) return Fail(Failure::Screen);
    if (!HeapRoom(heap::Kind::Layout,0x50000,0x8000) ||
        !HeapRoom(heap::Kind::Resource,0x28000,0x18000,0x80) ||
        !HeapRoom(heap::Kind::Command,0x50000,0x20000,0x80)) return Fail(Failure::Heap);
    Address previous=0;
    const auto parent=ProfileParent(), module=Module(true);
    if (!module) return Fail(Failure::Relocation);
    if (!parent || Read<std::uint16_t>(MenuProfiles+2*Menu)!=Profile) return Fail(Failure::Profile);
    if (!FindProfile(previous) || previous || !state.rows.Set(sessions)) return Fail(Failure::Actor);
    state.module=module; state.manager=Manager(); state.scene=Read<Address>(Scene);
    state.room=Read<std::uint8_t>(g_CurrentRoomId_addr);
    state.oldResult=Read<std::uint8_t>(g_MenuInputResult_addr);
    state.oldSelection=Read<std::uint32_t>(SelectedResult);
    confirmed.Clear(); confirmedChoice=Choice::None;
    state.bHeld=(ReadInputSnapshot().buttons & input::B) != 0;
    if (!reinterpret_cast<Menu_RequestOpen_t>(Request)(Menu,0)) { state={}; return Fail(Failure::Request); }
    state.requested=true;
    Write(g_MenuInputResult_addr,std::uint8_t(2));
    // 純正の生成入口をそのまま実行する。親・UI heap・生成状態を純正が扱う。
    // この同期呼出でCreatePrepareが画面一覧へattachするので、次のCreate/Calcより先に捕捉する。
    if (IsOpenRequest() && !Read<Address>(MenuTail))
        reinterpret_cast<void (*)(Address)>(PollOpen)(parent);
    const auto head=Read<Address>(g_MenuScreenListHead_addr);
    auto self=head?Read<Address>(head+12):0;
    if (!Actor(self).actor) {
        // 途中で破棄予約が立ちattachしなかった場合でも、事前に存在しなかった
        // 同profileを探し、純正の破棄完了まで貸出を保持する。
        state.unknownActor=!FindProfile(self);
    }
    state.owner=Actor(self);
    const bool created=state.owner.actor && !Read<std::uint8_t>(self+15);
    if (!created || !Install(self)) {
        Fail(!created?Failure::Profile:Failure::Install);
        state.failed=true;
        if (state.owner.actor) Destroy(false);
        if (IsOpenRequest()) Write(g_MenuOpenState_addr,std::uint8_t(1));
        if (!Owned()) Finish();
        return false;
    }
    return true;
}
void Step() {
    if (!Busy()) return;
    if (!Owned()) {
        if (state.unknownActor && Manager()==state.manager && Read<Address>(Scene)==state.scene) {
            Address found=0;
            if (!FindProfile(found)) return;
            state.unknownActor=false;
            state.owner=Actor(found);
            if (state.owner.actor) { Destroy(false); return; }
        }
        if (!state.cancel && !state.closing && !stopping.Get() && failure==Failure::None) Fail(Failure::Actor);
        // 成功・取消・生成途中失敗の全部で画面一覧の退場も見届ける。
        // 退場が遅いときは確定だけ破棄し、純正資源はまだ返却しない。
        if (!Finish() && state.frames<=180 && ++state.frames>180) {
            state.pending.Clear(); state.choice=Choice::None;
            if (!state.cancel && failure==Failure::None) Fail(Failure::Actor);
        }
        return;
    }
    if (MustDestroy()) { Destroy(false); return; }
    if (!state.installed) return;
    if (state.accepting) state.frames=0;
    else if (++state.frames>600) {
        if (!state.cancel && failure==Failure::None) Fail(Failure::Actor);
        Destroy(false);
    } // 資源準備や退場が止まったときだけ、安全側へ
}
bool Busy() { return state.requested; }
bool AcceptingInput() { return Busy() && state.accepting && !state.closing && !stopping.Get(); }
bool TakeConfirmed(island_sessions::Session &session) {
    if (stopping.Get() || state.cancel) { confirmed.Clear(); return false; }
    return !Busy() && confirmed.Take(session);
}
Choice TakeChoice() {
    if (Busy() || stopping.Get()) return Choice::None;
    const Choice choice=confirmedChoice;
    confirmedChoice=Choice::None;
    return choice;
}
bool BeginRefresh() {
    if (state.refreshing || !RefreshIdle()) return false;
    state.refreshing=true;
    return true;
}
bool FinishRefresh(std::span<const island_sessions::Session> sessions) {
    if (!state.refreshing || !RefreshIdle()) return false;
    if (!state.rows.Replace(sessions)) { state.failed=true; return false; }
    const auto list=state.owner.actor+ListOffset;
    // 純正の一覧更新：Fill→項目数、選択上限、スクロール、行表示を純正順序で更新する。
    reinterpret_cast<void (*)(Address)>(state.module+RefreshAt)(list);
    if (state.failed || Read<unsigned>(list+CountAt)!=state.rows.count) {
        state.failed=true; return false;
    }
    state.refreshing=false;
    state.footer.Reset(false);
    return true;
}
void AbortRefresh() {
    state.refreshing=false;
    state.footer.Reset(ReadInputSnapshot().touching);
}
bool Refreshing() { return Busy() && state.refreshing; }
void Cancel() {
    confirmed.Clear(); confirmedChoice=Choice::None;
    if (Busy()) {
        state.cancel=true; state.choice=Choice::None; state.accepting=false;
        state.ticket.Invalidate(); state.pending.Clear(); state.refreshing=false;
    }
}
void StopForExit() { stopping.Set(); }
void Shutdown() {
    StopForExit();
    if (Busy()) {
        // 通常終了では実行中の短い呼出の帰りを待ち、停止を確認してから表を外す。
        // フレーム停止時にも無限待ちせず、破棄予約と表の取り外しを優先する。
        for (unsigned n=0;n<32;++n) {
            bool detached=false;
            {
                PausedGame pause;
                if (callbacks.Get()==0 || n==31) {
                    detached=Owned()?Destroy(true):RestoreTables();
                    if (IsOpenRequest()) Write(g_MenuOpenState_addr,std::uint8_t(1));
                }
            }
            if (detached) break;
            BottomScreenWait(2);
        }
        // 生存中は貸出を返さない。プラグイン参照は先に外し、純正側が退場を続ける。
        if (!Owned() && !state.installed) Finish();
    }
    if (!Busy()) { confirmed.Clear(); confirmedChoice=Choice::None; }
    ready.Set(false);
}
} // namespace gohan::game::island_village_list
