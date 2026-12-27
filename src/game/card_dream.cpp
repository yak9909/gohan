#include "game/card_dream.hpp"

#ifdef __arm__
#include "game/bottom_screen.hpp"
#include "game/card_lifecycle.hpp"
#include "game/card_register.hpp"
#include "game/script_text.hpp"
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
// 夢見の館の16進入力 (531 parent / 574 child) を本人カードで再利用。
constexpr Address NameOpen = 0x001FE35C, NameClose = 0x001FE3B4;
constexpr Address NameObject = 0x0094A134, NameVtable = 0x008E7564, KeyboardVtable = 0x008F1D28;
constexpr Address NameFinish = 0x001FE7D4, NameWait = 0x001FE7AC, NoDestroyCallback = 0x00520074;
constexpr Address NameBuffer = 0x0098D070, NameBufferPtr = 0x0098D068, NameCapacity = 0x0098D06C;
constexpr Address TextSeed = 0x00958100, TextOffset = 0x00AD0260, TextKind = 0x009580E3, TextLimit = 0x00AD0160;
constexpr Address DreamDisplay = 0x006AE9E8, OwnPassport = 0x0094A00C, PassportVtable = 0x008E91EC;
constexpr Address KeyboardTitle = 0x00506EBC, EmitTitle = 0x005D600C, ShowTitle = 0x005D6074;
constexpr Address GetDream = 0x0076FABC, HasDream = 0x0076FAF8, SetDream = 0x006EEF04;
constexpr Address SharedNumber = 0x00949DA8;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned DreamOffset = 0x56F0, NetFlag = 0x132AD, NameProfile = 531, KeyboardProfile = 574;
constexpr unsigned PassportProfile = 549, PassportContent = 2048, PassportLayout = 1212, DreamAnim = 1824;
constexpr unsigned TitleLayout = 1384, TitleText = 1784;
static_assert(DreamOffset + 10 <= sizeof(AcnlPlayerSave));
bool ready = false, opening = false, initialized = false, closing = false, failed = false;
core::Signal stopping;
InputSession session;
using registration::ActorToken;
using registration::SameActor;
using registration::ProcessSlot;
ActorToken parentToken, keyboardToken;
struct Context {
    Address manager = 0, garden = 0, net = 0;
    std::uint32_t scene = 0, actor = 0, save = 0, resident = 0;
    std::uint8_t room = 0, own = 0, peers = 0;
    bool operator==(const Context &) const = default;
};
Context beforeContext;
std::uint64_t oldShared = 0, expectedShared = 0, parsed = 0;
std::uint8_t oldResult = 0, expectedResult = 0;
Address oldSeed = 0;
std::int32_t oldOffset = 0;
bool seeded = false, finishObserved = false, notification = false, validText = false, titleDrawn = false;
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
    if (stopping.Get() || !EditingEnabled() || value > Maximum || !Own(owner) || !SameContext()) return false;
    SavedAddress now;
    if (!ReadSaved(owner, now) || now != before) return false;
    // 読み出し側の桁補正と別欄を考慮して、生値と純正表示を一致させる。
    SavedAddress wanted;
    if (!PrepareSave(now, value, wanted) || (stopping.Get() || !EditingEnabled())) return false;
    if (wanted == now) return Has(owner) && Decoded(owner) == value;
    const Address field = owner + DreamOffset;
    // R0=保存欄、R2/R3=生値、stack=別欄を消すか。別欄は目標値を明示して設定する。
    reinterpret_cast<void (*)(Address, unsigned, std::uint64_t, unsigned)>(SetDream)(field, 0, wanted.raw, 0);
    Store(field + 9, wanted.legacy);
    SavedAddress after;
    if (ReadSaved(owner, after) && after == wanted && Has(owner) && Decoded(owner) == value) return true;
    // 本人・保存先を確認済みの同一フレーム内で、予想外の読み出しなら元の10バイトを戻す。
    Store(field, now.raw);
    Store(field + 8, now.flags);
    Store(field + 9, now.legacy);
    return false;
}
ActorToken Actor(Address self, Address vtable, unsigned profile) {
    Address table = 0, mgr = 0, listed = 0;
    std::uint32_t process = 0;
    std::uint16_t kind = 0;
    if (!self || !memory::IsHeapPointer(self) || !LoadDirect(self, table) || table != vtable ||
        !LoadDirect(self + 4, process) || !LoadDirect(self + 12, kind) || kind != profile ||
        !LoadDirect(g_BaseMgr_addr, mgr) || !memory::IsHeapPointer(mgr) ||
        !LoadDirect(mgr + ProcessSlot(process) * 20, listed) || listed != self) return {};
    return {self, process};
}
bool LiveParent(Address self) {
    unsigned mode = 0;
    return session.Child() == self && SameActor(parentToken, Actor(self, NameVtable, NameProfile)) &&
        LoadDirect(self + 8, mode) && mode == Kind;
}
bool ActiveParent(Address self) {
    Address active = 0;
    return LiveParent(self) && LoadDirect(NameObject, active) && active == self;
}
bool NativeBuffer() {
    Address ptr = 0; unsigned capacity = 0;
    return LoadDirect(NameBufferPtr, ptr) && ptr == NameBuffer && LoadDirect(NameCapacity, capacity) &&
        capacity == 17 && Writable(NameBuffer, 34);
}
bool MenuIdle() {
    Address keyboard = 0;
    return LoadDirect(g_BsSkb_addr, keyboard) && !keyboard &&
        reinterpret_cast<bool (*)()>(Menu_IsIdleAndEmpty_addr)();
}
bool Remember(Address self) {
    const auto token = Actor(self, NameVtable, NameProfile);
    unsigned mode = 0;
    if (!token.address || !LoadDirect(self + 8, mode) || mode != Kind ||
        (parentToken.address && !SameActor(parentToken, token)) || !session.Attach(self)) return false;
    parentToken = token;
    Address keyboard = 0;
    if (LoadDirect(self + 32, keyboard) && keyboard) {
        const auto child = Actor(keyboard, KeyboardVtable, KeyboardProfile);
        if (!child.address || (keyboardToken.address && !SameActor(keyboardToken, child))) return false;
        keyboardToken = child;
    }
    return true;
}
bool ChildMatch(Address parent, Address &keyboard) {
    return LiveParent(parent) && LoadDirect(parent + 32, keyboard) && keyboard &&
        SameActor(keyboardToken, Actor(keyboard, KeyboardVtable, KeyboardProfile));
}
bool NoOtherInput() {
    Address active = 0, keyboard = 0, list = 0;
    std::uint8_t state = 0;
    return LoadDirect(NameObject, active) && (!active || ActiveParent(active)) &&
        LoadDirect(g_BsSkb_addr, keyboard) &&
        (!keyboard || SameActor(keyboardToken, Actor(keyboard, KeyboardVtable, KeyboardProfile))) &&
        LoadDirect(g_MenuOpenState_addr, state) && state == 1 &&
        LoadDirect(g_MenuScreenListHead_addr, list) && !list;
}
void Fail() { session.Abort(); failed = true; }
void NameStarted(Address self) {
    Address active = 0;
    if (!session.Busy() || initialized ||
        (!opening && (!LoadDirect(NameObject, active) || active != self ||
         (parentToken.address && !LiveParent(self))))) return;
    if (!Remember(self)) { Fail(); return; }
    if (session.Aborted()) return;
    if (!SameContext() || !Own(session.Owner()) || stopping.Get() || !EditingEnabled()) {
        session.Abort(); return;
    }
    std::uint16_t limit = 0;
    std::uint8_t kind = 0;
    if (!NativeBuffer() || !keyboardToken.address || !LoadDirect(TextLimit, limit) || limit != DigitCount ||
        !LoadDirect(TextKind, kind) || kind != 17 ||
        !LoadDirect(TextSeed, oldSeed) || !LoadDirect(TextOffset, oldOffset)) { Fail(); return; }
    const auto text = Encode(session.Seed());
    seeded = registration::SeedNativeName(text.data(), session.Seed().digits);
    initialized = seeded;
    if (!initialized) Fail();
}
void NameFinishing(Address self) {
    if (!ActiveParent(self) || finishObserved) return;
    Address keyboard = 0, active = 0;
    if (!ChildMatch(self, keyboard) || !LoadDirect(g_BsSkb_addr, active) || active != keyboard) { Fail(); return; }
    if (stopping.Get() || !EditingEnabled() || !SameContext() || !Own(session.Owner())) session.Abort();
    if (!LoadDirect(g_MenuInputResult_addr, expectedResult)) { Fail(); return; }
    finishObserved = true;
    InputText input{};
    validText = NativeBuffer() && LoadDirect(NameBuffer, input) && Decode(input, parsed) && parsed != 0;
    // 取消・不正値は純正の共有値変換に入れない。純正の退場は通す。
    if (expectedResult == 1 && (!initialized || session.Aborted() || !validText)) {
        if (!Writable(g_MenuInputResult_addr, 1)) { Fail(); return; }
        Store(g_MenuInputResult_addr, std::uint8_t(0));
        expectedResult = 0;
        if (!session.Aborted()) Fail();
    }
}
void NameFinished(Address self) {
    if (!ActiveParent(self) || !finishObserved || session.Finished()) return;
    Address calc = 0;
    if (!LoadDirect(self + 20, calc) || calc != NameWait) { Fail(); return; }
    std::uint8_t result = 0;
    if (!LoadDirect(SharedNumber, expectedShared) || !LoadDirect(g_MenuInputResult_addr, result) || result != expectedResult) {
        Fail(); return;
    }
    notification = true;
    const bool match = validText && expectedShared == parsed;
    if (stopping.Get() || !EditingEnabled() || !SameContext() || !Own(session.Owner())) session.Abort();
    if (!session.End(self, expectedResult, expectedShared, match) || !session.Valid()) Fail();
}
void RestoreSettings() {
    if (!SameContext() || !NoOtherInput()) return;
    std::uint64_t shared = 0;
    std::uint8_t result = 0;
    if (notification && LoadDirect(SharedNumber, shared) && LoadDirect(g_MenuInputResult_addr, result) &&
        OwnNotification(true, true, shared, result, expectedShared, expectedResult) &&
        Writable(SharedNumber, 8) && Writable(g_MenuInputResult_addr, 1)) {
        Store(SharedNumber, oldShared);
        Store(g_MenuInputResult_addr, oldResult);
    }
    Address keyboard = 0, seed = 0;
    std::int32_t offset = 0;
    if (seeded && LoadDirect(g_BsSkb_addr, keyboard) && !keyboard &&
        LoadDirect(TextSeed, seed) && seed == NameBuffer &&
        LoadDirect(TextOffset, offset) && offset == 0 && Writable(TextSeed, 4) && Writable(TextOffset, 4)) {
        Store(TextSeed, oldSeed);
        Store(TextOffset, oldOffset);
    }
}
void ClearSession() {
    session.Clear(); parentToken = {}; keyboardToken = {};
    beforeContext = {};
    oldShared = expectedShared = parsed = 0; oldResult = expectedResult = 0;
    oldSeed = 0; oldOffset = 0;
    opening = initialized = closing = failed = seeded = finishObserved = notification = validText = titleDrawn = false;
}
void TryCancel() {
    const auto parent = session.Child();
    if (!ActiveParent(parent) || closing) return;
    if (!Remember(parent)) return;
    Address keyboard = 0, active = 0, calc = 0;
    if (ChildMatch(parent, keyboard) && LoadDirect(g_BsSkb_addr, active) && active == keyboard) {
        CloseBottomKeyboard();
    } else if (LoadDirect(parent + 32, keyboard) && !keyboard &&
        LoadDirect(parent + 20, calc) && calc == NameFinish) {
        reinterpret_cast<int (*)()>(NameClose)();
        closing = true;
    }
}
bool MarkDestroy(ActorToken saved, Address vtable, unsigned profile) {
    Address callback = 0;
    std::uint8_t phase = 0;
    if (!SameActor(saved, Actor(saved.address, vtable, profile)) ||
        !LoadDirect(vtable + 56, callback) || callback != NoDestroyCallback ||
        !LoadDirect(saved.address + 14, phase)) return false;
    if (phase == 2) return true;
    if (!Writable(saved.address + 15, 1)) return false;
    Store(saved.address + 15, std::uint8_t(1));
    return true;
}
void StopNativeSession() {
    if (!session.Busy()) return;
    session.Abort();
    RestoreSettings();
    const auto parent = session.Child();
    if (ActiveParent(parent)) Remember(parent);
    unsigned mode = 0;
    if (LoadDirect(parent + 8, mode) &&
        MayNeutralize(SameActor(parentToken, Actor(parent, NameVtable, NameProfile)), mode) &&
        Writable(parent + 8, 4)) Store(parent + 8, unsigned(2));
    Address active = 0, keyboard = 0, calc = 0;
    unsigned adjustment = 0;
    if (LoadDirect(NameObject, active) && (!active || active == parent)) {
        if (LoadDirect(g_BsSkb_addr, keyboard) && (!keyboard || keyboard == keyboardToken.address))
            MarkDestroy(keyboardToken, KeyboardVtable, KeyboardProfile);
        MarkDestroy(parentToken, NameVtable, NameProfile);
    } else if (SameActor(parentToken, Actor(parent, NameVtable, NameProfile)) &&
        LoadDirect(parent + 20, calc) && calc == NameFinish &&
        LoadDirect(parent + 24, adjustment) && !adjustment && Writable(parent + 20, 8)) {
        Store(parent + 20, NameWait);
    }
}
struct Word { const void *const *table; const char16_t *text; };
const char16_t *WordText(const Word *word) { return word->text; }
void DrawTitle(Address layout) {
    Address keyboard = 0, live = 0;
    std::uint8_t kind = 0;
    if (ready && initialized && !titleDrawn && !stopping.Get() && EditingEnabled() && !session.Aborted() &&
        ActiveParent(session.Child()) && ChildMatch(session.Child(), keyboard) &&
        LoadDirect(keyboard + TitleLayout, live) && live == layout &&
        LoadDirect(TextKind, kind) && kind == 17 && SameContext() &&
        memory::Readable(layout + TitleText, 256)) {
        const auto marked = ScriptText(u"{夢番地|ゆめばんち}を　{変更|へんこう}します");
        const void *const table[] = {nullptr, nullptr, nullptr, reinterpret_cast<const void *>(WordText)};
        const Word word{table, marked.c_str()};
        reinterpret_cast<void (*)(Address, const Word *)>(EmitTitle)(layout + TitleText, &word);
        reinterpret_cast<void (*)(Address)>(ShowTitle)(layout + TitleText);
        titleDrawn = true;
    }
}
__attribute__((noinline)) Address OnTitle(Address layout) {
    CallbackScope scope;
    auto &ctx = CTRPluginFramework::HookContext::GetCurrent();
    const auto result = ctx.OriginalFunction<Address>(layout);
    DrawTitle(layout);
    return result;
}
struct DisplayState {
    ActorToken actor{};
    Address owner = 0, content = 0, transform = 0;
    unsigned published = 0;
    float frame = 0;
    bool modified = false, animated = false, refreshed = false;
    SavedAddress rendered{};
};
DisplayState display;
bool DisplayAlive() {
    Address active = 0;
    return display.actor.address && LoadDirect(OwnPassport, active) && active == display.actor.address &&
        SameActor(display.actor, Actor(active, PassportVtable, PassportProfile)) &&
        display.content == active + PassportContent && Own(display.owner);
}
void RestoreAnimation() {
    if (!display.modified || !display.animated) return;
    const Address animAddress = display.content + DreamAnim;
    alignas(8) UiAnim prior;
    if (!LoadDirect(animAddress, prior) || reinterpret_cast<Address>(prior.transform) != display.transform || prior.bound) return;
    auto *layout = reinterpret_cast<SsysMaLayoutNode *>(display.content + PassportLayout);
    auto *anim = reinterpret_cast<UiAnim *>(animAddress);
    auto *group = reinterpret_cast<SsysMaLayoutNode_FindGroup_t>(SsysMaLayoutNode_FindGroup_addr)(layout, "G_nmb_00");
    if (!group) return;
    reinterpret_cast<vc_ACSYSTEM_DATA1_t>(vc_ACSYSTEM_DATA1_addr)(layout, anim, group, false);
    reinterpret_cast<UiAnim_SetFrame_t>(UiAnim_SetFrame_addr)(anim, display.frame);
    reinterpret_cast<vc_ACSYSTEM_DATA2_t>(vc_ACSYSTEM_DATA2_addr)(layout);
    reinterpret_cast<vc_DATA3_t>(vc_DATA3_addr)(layout, anim, group, false);
}
__attribute__((noinline)) void *OnDisplay(Address content, Address field, unsigned published) {
    CallbackScope scope;
    auto &ctx = CTRPluginFramework::HookContext::GetCurrent();
    Address active = 0;
    const Address passport = content >= PassportContent ? content - PassportContent : 0;
    const Address owner = field >= DreamOffset ? field - DreamOffset : 0;
    const auto token = Actor(passport, PassportVtable, PassportProfile);
    const bool ours = !stopping.Get() && token.address && LoadDirect(OwnPassport, active) &&
        (!active || active == passport) && Own(owner);
    const bool repeat = ours && SameActor(display.actor, token) && display.owner == owner;
    if (repeat && display.modified) RestoreAnimation();
    auto *result = ctx.OriginalFunction<void *>(content, field, published);
    if (!ours) return result;
    display = {token, owner, content, 0, published, 0, false, false, EditingEnabled(), {}};
    if (!ReadSaved(owner, display.rendered)) display.refreshed = false;
    if (!EditingEnabled()) return result;
    if (Has(owner)) {
        if (published) return result;
        alignas(8) UiAnim saved;
        if (!LoadDirect(content + DreamAnim, saved) || !saved.transform || saved.bound) { display.refreshed = false; return result; }
        display.transform = reinterpret_cast<Address>(saved.transform); display.frame = saved.cur_time;
        display.animated = true;
        result = ctx.OriginalFunction<void *>(content, field, 1u);
        display.modified = true;
    } else if (memory::Readable(content + PassportLayout, sizeof(SsysMaLayoutNode))) {
        auto *pane = reinterpret_cast<SsysMaLayoutNode_FindPane_t>(SsysMaLayoutNode_FindPane_addr)(
            reinterpret_cast<SsysMaLayoutNode *>(content + PassportLayout), "N_dream_00");
        const auto address = reinterpret_cast<Address>(pane) + offsetof(NwLytPane, flags);
        std::uint8_t flags = 0;
        if (pane && Load(address, flags) && Writable(address, 1)) {
            Store(address, std::uint8_t(flags | 1)); display.modified = true;
        }
    }
    return result;
}
const HookSpec Hooks[] = {
    {{KeyboardTitle, 32, 0x4D48CD1F}, reinterpret_cast<Address>(OnTitle), HookKind::Mitm},
    {{DreamDisplay, 32, 0xA33CF377}, reinterpret_cast<Address>(OnDisplay), HookKind::Mitm},
};
HookBatch batch(NativeHookBackend(), Hooks);
constexpr CodeCheck Checks[] = {
    {SetDream, 32, 0xCCDB76AC}, {GetDream, 32, 0x31D453CB}, {HasDream, 32, 0x17469C48},
    {NameOpen, 32, 0xF2F0D229}, {NameClose, 32, 0xE239ADB6}, {NameWait, 32, 0x3FFF4270},
    {EmitTitle, 32, 0x7E0BE37B}, {ShowTitle, 32, 0x17AD4E06},
    {Menu_IsIdleAndEmpty_addr, 16, 0x318D59B4},
    {Save_GetCurrentPlayer_addr, 24, 0xEA15A663}, {vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD},
    {UiAnim_SetFrame_addr, 16, 0x3AE6C126}, {SsysMaLayoutNode_FindGroup_addr, 16, 0x9ECC6B1A},
    {vc_ACSYSTEM_DATA1_addr, 16, 0x2D0E18BA}, {vc_ACSYSTEM_DATA2_addr, 16, 0x1212F378},
    {vc_DATA3_addr, 16, 0xB6AB54D5}, {SsysMaLayoutNode_FindPane_addr, 16, 0x3BB06F64},
    {NoDestroyCallback, 4, 0xEA0B21DE}, {0x0051F4D8, 32, 0x33B3AE87},
    {0x005200E0, 32, 0x514D4814}, {0x0051FA90, 32, 0xE814A216},
};
}
bool Wire() {
    if (ready) return true;
    stopping.Set(false);
    if (!VerifyNative(Checks) || !registration::SetNameObserver(NameStarted, NameFinishing, NameFinished)) return false;
    if (batch.Wire() != Result::Ok) {
        registration::SetNameObserver(nullptr, nullptr, nullptr); return false;
    }
    ready = true;
    return true;
}
bool Busy() { return session.Busy(); }
void RequestShutdown() { stopping.Set(); }
void Shutdown() {
    RequestShutdown();
    StopNativeSession();
    ClearSession(); display = {};
    ready = false;
    registration::SetNameObserver(nullptr, nullptr, nullptr);
    batch.ShutdownStopped();
}
bool CanBegin(Address owner) {
    return ready && !stopping.Get() && EditingEnabled() && !Busy() && Own(owner) &&
        !registration::Busy() && NativeBuffer() && Writable(SharedNumber, 8) && Writable(g_MenuInputResult_addr, 1);
}
bool Begin(Address owner) {
    Address active = 0;
    if (!CanBegin(owner) || !MenuIdle() || !LoadDirect(NameObject, active) || active) return false;
    std::uint32_t flags = 0;
    SavedAddress saved;
    Context context;
    if (!Load(vc_MENU_FLAGS_addr, flags) || !(flags & 4u) || !ReadSaved(owner, saved) || !ReadContext(context) ||
        !Load(SharedNumber, oldShared) || !Load(g_MenuInputResult_addr, oldResult)) return false;
    const auto initial = Initial(Decoded(owner), Has(owner));
    if (stopping.Get() || !EditingEnabled() ||
        !session.Begin(owner, saved, initial)) return false;
    beforeContext = context;
    opening = true;
    const bool opened = reinterpret_cast<int (*)(unsigned)>(NameOpen)(Kind) != 0;
    opening = false;
    if (LoadDirect(NameObject, active) && active && Remember(active)) return true;
    if (session.Child()) { Fail(); return true; }
    if (opened) { Fail(); return true; }
    ClearSession();
    return false;
}
void Abort() {
    if (!Busy()) return;
    session.Abort(); TryCancel();
}
PollResult Step() {
    if (!Busy()) return PollResult::Failed;
    if (stopping.Get() || !EditingEnabled() || !Own(session.Owner()) || !SameContext()) session.Abort();
    if (session.Aborted()) TryCancel();
    Address active = 0;
    if (!LoadDirect(NameObject, active)) return PollResult::Pending;
    if (active == session.Child() && ActiveParent(active)) {
        // 初期化フックより先にレイアウトが作られた場合も、公開済みの所有子に一度だけ表示。
        Address keyboard = 0, live = 0, layout = 0;
        if (!titleDrawn && ChildMatch(active, keyboard) && LoadDirect(g_BsSkb_addr, live) && live == keyboard &&
            LoadDirect(keyboard + TitleLayout, layout) && layout) DrawTitle(layout);
        std::uint8_t done = 0;
        if (LoadDirect(active + 28, done) && done) {
            if (!session.Finished() && !session.Aborted()) Fail();
            reinterpret_cast<int (*)()>(NameClose)();
            closing = true;
        }
        return PollResult::Pending;
    }
    if (active || !MenuIdle()) return PollResult::Pending;
    const auto owner = session.Owner();
    SavedAddress saved;
    const bool finished = !failed && !stopping.Get() && EditingEnabled() && initialized &&
        session.Valid() && !session.Aborted() && Own(owner) && SameContext() && ReadSaved(owner, saved);
    bool success = finished;
    if (finished && expectedResult == 1)
        success = session.Commit(owner, saved, stopping.Get()) && Apply(owner, session.Number(), saved);
    RestoreSettings();
    ClearSession();
    return success ? PollResult::Finished : PollResult::Failed;
}
void RefreshDisplay() {
    if (!ready || stopping.Get() || !EditingEnabled() || !DisplayAlive()) return;
    SavedAddress current;
    std::uint8_t publicFlags = 0;
    if (!ReadSaved(display.owner, current) || !Load(display.owner + 0x5712, publicFlags)) return;
    const unsigned published = (publicFlags >> 3) & 1u;
    if (Has(display.owner) && !published) {
        alignas(8) UiAnim anim;
        if (!LoadDirect(display.content + DreamAnim, anim) || !anim.transform || anim.bound) return;
    }
    if (!DisplayCurrent(display.refreshed, display.rendered, current, display.published, published)) {
        reinterpret_cast<void *(*)(Address, Address, unsigned)>(DreamDisplay)(
            display.content, display.owner + DreamOffset, published);
    }
}
bool RestoreDisplay() {
    if (!EditingEnabled() || stopping.Get()) display.refreshed = false;
    if (!ready || !display.modified) return true;
    Address active = 0;
    if (!SameActor(display.actor, Actor(display.actor.address, PassportVtable, PassportProfile))) {
        display = {}; return true;
    }
    if (!LoadDirect(OwnPassport, active)) return false;
    const auto current = reinterpret_cast<Address>(player::LocalSave());
    if ((active && active != display.actor.address) || (current && current != display.owner)) {
        display = {}; return true;
    }
    if ((EditingEnabled() && !stopping.Get()) || !DisplayAlive()) return false;
    std::uint8_t flags = 0;
    if (!Load(display.owner + 0x5712, flags)) return false;
    RestoreAnimation();
    display.modified = false;
    reinterpret_cast<void *(*)(Address, Address, unsigned)>(DreamDisplay)(
        display.content, display.owner + DreamOffset, (flags >> 3) & 1u);
    return true;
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
void RefreshDisplay() {}
bool RestoreDisplay() { return true; }
} // namespace gohan::game::card::dream
#endif
