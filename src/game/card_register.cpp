#include "game/card_register.hpp"
#include <cstddef>
#include <cstring>
#include <tuple>

#ifdef __arm__
#include "core/signal.hpp"
#include "game/bottom_screen.hpp"
#include "game/card_lifecycle.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/card_owner.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#endif

namespace gohan::game::card::registration {
bool AcceptedName(unsigned result, const Name &input, unsigned limit, Name &out) {
    if (result != 2 || !limit || limit >= input.size() || !input[0]) return false;
    Name next{};
    unsigned i = 0;
    for (; i <= limit && input[i]; ++i) {
        if (i == limit) return false;
        next[i] = input[i];
    }
    out = next;
    return true;
}
bool UpdateName(NamedId &current, const NamedId &original, const Name &accepted) {
    if (current != original) return false;
    current.name = accepted;
    return true;
}
bool UpdateTown(NamedId &town, NamedId &residentTown, const NamedId &originalTown,
                const NamedId &originalResidentTown, const Name &accepted) {
    if (town != originalTown || residentTown != originalResidentTown || town.id != residentTown.id) return false;
    town.name = accepted;
    residentTown.name = accepted;
    return true;
}
bool OldNames::Has(const std::uint16_t *name) const {
    for (unsigned i = 0; i < count; ++i)
        if (!std::memcmp(names[i].data(), name, sizeof(Name))) return true;
    return false;
}
void OldNames::Add(const Name &name, const Name &accepted) {
    if (name[0] && name != accepted && count < names.size() && !Has(name.data())) names[count++] = name;
}
unsigned RenameCopies(std::uint16_t *data, unsigned length, std::uint16_t id, const OldNames &old, const Name &accepted) {
    constexpr unsigned Chars = std::tuple_size_v<Name>;
    unsigned changed = 0;
    if (!id || !old.count) return 0;
    for (unsigned i = 0; i + Chars < length; ++i) {
        if (data[i] != id || !old.Has(data + i + 1)) continue;
        std::memcpy(data + i + 1, accepted.data(), sizeof(Name));
        i += Chars;
        ++changed;
    }
    return changed;
}

#ifdef __arm__
namespace {
using namespace generated;
using Address = std::uintptr_t;
using CTRPluginFramework::HookContext;

constexpr unsigned PlayerId = 21926, PlayerTownId = 21948, Birth = 21972, RegisteredDate = 21974;
constexpr unsigned GardenTownId = 0x80 + 401720, GardenSize = 0x89B00;
// 住民10人。先頭に住む村、途中に会った人の記録16人分（先頭に住人、続けてその人の村）。
constexpr unsigned Villagers = 168612, VillagerSize = 9496, Memories = 2286, MemorySize = 242;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr Address NameObject = 0x0094A134, NameVtable = 0x008E7564, DateVtable = 0x008EA81C;
constexpr Address KeyboardVtable = 0x008F1D28, NoDestroyCallback = 0x00520074;
constexpr unsigned NameProfile = 531, DateProfile = 557, KeyboardProfile = 574;
constexpr Address RequestedMenu = 0x00949D1F, RequestedArg = 0x00949D20, RequestedTitle = 0x00949D6C;
constexpr Address NameOpen = 0x001FE35C, NameClose = 0x001FE3B4;
constexpr Address NameInit = 0x001FE4F0, NameFinish = 0x001FE7D4, NameWait = 0x001FE7AC;
constexpr Address NameBufferPtr = 0x0098D068, NameBufferCapacity = 0x0098D06C, NameBuffer = 0x0098D070;
constexpr Address TextSeed = 0x00958100, TextReady = 0x009580E1, TextResult = 0x00AD0278;
constexpr Address TextSeedOffset = 0x00AD0260, TextManagerPtr = 0x00958114;
constexpr Address TextManagerVtable = 0x008FDAB4, SetText = 0x00522638, SetCursor = 0x00522020;
constexpr Address TextButtonCount = 0x00AD0144, TextLimit = 0x00AD0160;
constexpr Address TextLabels = 0x00986508, ResetTextLabels = 0x006D1A84;
constexpr Address DateOpen = 0x006D2304, DateInit = 0x0028B360, DateFinish = 0x0028C46C;
constexpr Address DateLoad = 0x0028C0CC, DateYearLabel = 0x0028A4C8, DateMonthLabel = 0x0028AABC;
constexpr Address DateDayLabel = 0x0028A1AC, DateWeekLabel = 0x0028AB7C;
constexpr Address MakeDate = 0x002FD5E8, AttachBoth = 0x0022C2EC;
constexpr Address ButtonLabels = 0x00268DA4, ButtonResults = 0x00268CA0, DateBgBusy = 0x0076592C;
constexpr Address Destroy = 0x0051F4C0;
constexpr unsigned DateMode = 1596, DateOriginal = 1564, DateYear = 1576, DateMonth = 1580, DateDay = 1584;

struct Session {
    Field field = Field::None;
    Address owner = 0, garden = 0, object = 0;
    unsigned room = 0;
    ActorToken actor{}, keyboard{};
    unsigned oldTitle = 0;
    std::uint8_t oldMenuResult = 0;
    bool dateRequested = false;
    NamedId player{}, residentTown{}, town{};
    std::uint8_t month = 0, day = 0;
    std::array<unsigned, 3> labels{};
    Address seed = 0;
    int seedOffset = -1;
    Birthday initialDate{0, 0};
    std::uint32_t registered = 0;
    RegistrationDate initialRegistered{};
    unsigned buttons = 0;
    bool configured = false, dateDisplayed = false;
    bool initialized = false, consumed = false, closing = false, abort = false, failed = false;
};
Session session;
core::Signal stopping;
bool namesReady = false, datesReady = false, openingName = false;
NameObserver nameStarted = nullptr, nameFinishing = nullptr, nameFinished = nullptr;
template<class T> T &At(Address p, unsigned off = 0) { return *reinterpret_cast<T *>(p + off); }
template<class T> bool Load(Address p, T &v) {
    if (!memory::Readable(p, sizeof(T))) return false;
    std::memcpy(&v, reinterpret_cast<const void *>(p), sizeof(T));
    return true;
}
template<class T> Address Addr(T *p) { return reinterpret_cast<Address>(p); }
bool Writable(Address address, unsigned size) {
    MemInfo area; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
           (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) && address >= area.base_addr &&
           address - area.base_addr <= area.size && size <= area.size - (address - area.base_addr);
}
// actor+4の全IDを照合する。slotだけ、またはアドレスだけで再利用を判定しない。
ActorToken ReadActor(Address self, Address vtable, unsigned profile) {
    Address table = 0, mgr = 0, listed = 0;
    std::uint32_t process = 0;
    std::uint16_t kind = 0;
    if (!self || !memory::IsHeapPointer(self) || !Load(self, table) || table != vtable ||
        !Load(self + 4, process) || !Load(self + 12, kind) || kind != profile ||
        !Load(g_BaseMgr_addr, mgr) || !memory::IsHeapPointer(mgr) ||
        !Load(mgr + ProcessSlot(process) * 20, listed) || listed != self) return {};
    return {self, process};
}
// 画面リストより先に生成されるactorも認識する。管理表は1024枠で固定。
// 別の日付画面や複数候補、未読領域は識別不能として不許可。
bool FindDateActor(ActorToken &out, unsigned expectedMode) {
    Address mgr = 0;
    if (!Load(g_BaseMgr_addr, mgr) || !memory::IsHeapPointer(mgr) || !memory::Readable(mgr, 1024u * 20u)) return false;
    out = {};
    for (unsigned i = 0; i < 1024; ++i) {
        const auto self = At<Address>(mgr, 20 * i);
        if (!self) continue;
        Address table = 0;
        if (!Load(self, table)) return false;
        if (table != DateVtable) continue;
        unsigned parameter = 0;
        const auto found = ReadActor(self, DateVtable, DateProfile);
        if (out.address || !found.address || ProcessSlot(found.process) != i ||
            !Load(self + 8, parameter) || parameter != expectedMode) return false;
        out = found;
    }
    return true;
}
void RememberName(Address self) {
    session.object = self;
    session.actor = ReadActor(self, NameVtable, NameProfile);
    Address keyboard = 0;
    if (Load(self + 32, keyboard) && keyboard) session.keyboard = ReadActor(keyboard, KeyboardVtable, KeyboardProfile);
}
void RememberDate(Address self) {
    session.object = self;
    session.actor = ReadActor(self, DateVtable, DateProfile);
}
// 3つの型の破棄要求コールバックは何もしない。同じ印を立て、通常フレームが
// 破棄・子の再帰破棄・解放を進める。停止中にゲームの関数は呼ばない。
bool MarkDestroy(ActorToken saved, Address vtable, unsigned profile) {
    Address callback = 0;
    std::uint8_t phase = 0;
    if (!SameActor(saved, ReadActor(saved.address, vtable, profile)) ||
        !Load(vtable + 56, callback) || callback != NoDestroyCallback || !Load(saved.address + 14, phase)) return false;
    if (phase == 2) return true; // 既にゲームの破棄工程にいる。
    if (!Writable(saved.address + 15, 1)) return false;
    At<std::uint8_t>(saved.address, 15) = 1;
    return true;
}
// mode0/1、49の無条件保存だけを抑止。入力値/保存欄には触れない。
void Neutralize(ActorToken saved, Address vtable, unsigned profile, unsigned offset) {
    unsigned mode = 0;
    if (!SameActor(saved, ReadActor(saved.address, vtable, profile)) || !Load(saved.address + offset, mode)) return;
    const auto next = ShutdownMode(session.field, mode);
    if (next != mode && Writable(saved.address + offset, sizeof(mode))) At<unsigned>(saved.address, offset) = next;
}
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) && !thread && !offset && !size;
}
bool Own(Address owner, Address garden) {
    return IdleSave() && At<Address>(g_GardenSaveBasePtr_addr)==garden &&
           owner_check::Owns(owner,garden);
}
bool OwnStill() {
    return session.room == clock::Room() && Own(session.owner, session.garden);
}
bool NameField() { return session.field == Field::Player || session.field == Field::Town; }
unsigned NameMode() { return session.field == Field::Town ? 1 : 0; }
bool MatchName(Address self) {
    return NameField() && self && self == session.object &&
        memory::Readable(self, 36) && At<Address>(self) == NameVtable && At<unsigned>(self, 8) == NameMode() &&
        (!session.actor.address || SameActor(session.actor, ReadActor(self, NameVtable, NameProfile)));
}
bool MatchDate(Address self) {
    return DateRoute(session.field) && self && self == session.object &&
        memory::Readable(self, 11852) && At<Address>(self) == DateVtable &&
        At<std::uint8_t>(self, 36) == DateRoute(session.field) &&
        At<unsigned>(self, DateMode) == (session.field == Field::RegistrationDate ? 50u : 49u) &&
        (!session.actor.address || SameActor(session.actor, ReadActor(self, DateVtable, DateProfile)));
}
bool NativeNameBuffer() {
    return At<Address>(NameBufferPtr) == NameBuffer && At<unsigned>(NameBufferCapacity) == 17 &&
        Writable(NameBuffer, 34);
}
bool MenuIdle() {
    return clock::MenuIdle() && !At<Address>(g_BsSkb_addr);
}
bool DateListed(Address self) {
    auto *node = At<g_MenuScreenListHead_t>(g_MenuScreenListHead_addr);
    for (unsigned i = 0; node && i < 16; ++i) {
        if (!memory::Readable(Addr(node), sizeof(*node))) return false;
        if (Addr(node->actor) == self && memory::Readable(self, 37) && At<std::uint8_t>(self, 36) == DateRoute(session.field)) return true;
        node = node->next;
    }
    return false;
}
bool DateRequestMatches() {
    std::uint8_t menu = 0, arg = 0;
    unsigned title = 0;
    return session.dateRequested && Load(RequestedMenu, menu) && Load(RequestedArg, arg) &&
        Load(RequestedTitle, title) && DateRoute(session.field) && menu == DateRoute(session.field) && !arg && title == 79;
}
bool CancelQueuedDate() {
    std::uint8_t state = 0, menu = 0, arg = 0, result = 0;
    unsigned title = 0;
    Address list = 0, keyboard = 0;
    if (session.object || !Load(g_MenuOpenState_addr, state) || !Load(RequestedMenu, menu) ||
        !Load(RequestedArg, arg) || !Load(RequestedTitle, title) || !Load(g_MenuScreenListHead_addr, list) ||
        !Load(g_BsSkb_addr, keyboard) || !DateRequest(session.field, session.dateRequested, !list, !keyboard, state, menu, arg, title) ||
        !Writable(g_MenuOpenState_addr, 1)) return false;
    // 開く要求だけ取消す。生成済のリストや他の要求は変更しない。
    At<std::uint8_t>(g_MenuOpenState_addr) = 1;
    if (Writable(RequestedTitle, sizeof(title))) At<unsigned>(RequestedTitle) = session.oldTitle;
    if (Load(g_MenuInputResult_addr, result) && result == 2 && Writable(g_MenuInputResult_addr, 1))
        At<std::uint8_t>(g_MenuInputResult_addr) = session.oldMenuResult;
    session.dateRequested = false;
    session.closing = true;
    return true;
}
ActorToken PendingDateActor() {
    // 初期化をまだ捕捉していない時も、自己の受理した要求から唯一の登録済actorに限る。
    if (!DateRequestMatches()) return {};
    std::uint8_t state = 0;
    g_MenuScreenListHead_t head = nullptr;
    if (!Load(g_MenuOpenState_addr, state) || (state != 1 && state != 3) ||
        !Load(g_MenuScreenListHead_addr, head)) return {};
    if (!head) {
        // まだpre slot2を通っていない作成時は、Beginで存在しなかった唯一のactorを探す。
        ActorToken actor;
        return state == 3 && FindDateActor(actor, DateRoute(session.field)) ? actor : ActorToken{};
    }
    if (!memory::Readable(Addr(head), sizeof(*head)) || head->next) return {};
    const Address self = Addr(head->actor);
    std::uint8_t menu = 0;
    if (!self || !Load(self + 36, menu) || menu != DateRoute(session.field)) return {};
    return ReadActor(self, DateVtable, DateProfile);
}
void MarkFailure() { session.failed = true; session.abort = true; }
// 531の初期化が作ったのは同じ574。文字種・制限は変えず、純正の2ボタンと初期文字列だけ選ぶ。
__attribute__((noinline)) std::uint64_t InitName(Address self) {
    CallbackScope scope;
    auto &hook = HookContext::GetCurrent();
    const auto result = hook.OriginalFunction<std::uint64_t>(self);
    if (nameStarted && self && memory::Readable(self, 36) && At<Address>(self) == NameVtable &&
        At<unsigned>(self, 8) == 10) nameStarted(self);
    if (openingName && NameField() && !session.object && self && memory::Readable(self, 36) &&
        At<Address>(self) == NameVtable && At<unsigned>(self, 8) == NameMode()) RememberName(self);
    if (!MatchName(self)) return result;
    // 初期化が後のフレームに回った場合も子生成の直後に一度だけ捕捉する。
    if (!session.actor.address) session.actor = ReadActor(self, NameVtable, NameProfile);
    if (!session.keyboard.address && At<Address>(self, 32))
        session.keyboard = ReadActor(At<Address>(self, 32), KeyboardVtable, KeyboardProfile);
    if (stopping.Get() || !EditingEnabled()) { session.abort = true; return result; }
    if (!OwnStill() || !NativeNameBuffer() || !At<Address>(self, 32)) {
        MarkFailure(); return result;
    }
    const auto &seed = session.field == Field::Town ? session.town.name : session.player.name;
    const unsigned limit = At<std::uint16_t>(TextLimit);
    if (!limit || limit >= seed.size()) { MarkFailure(); return result; }
    const Name initial = InitialName(seed, limit);
    session.seed = At<Address>(TextSeed);
    session.seedOffset = At<int>(TextSeedOffset);
    if (!SeedNativeName(initial.data(), limit)) { MarkFailure(); return result; }
    session.buttons = At<unsigned>(TextButtonCount);
    for (unsigned i = 0; i < session.labels.size(); ++i) session.labels[i] = At<unsigned>(TextLabels, 4 * i);
    session.configured = true;
    // 登録時の文字種・タイトルのまま、同じキーボードの取消/決定の2ボタン構成を選ぶ。
    reinterpret_cast<void *(*)()>(ResetTextLabels)();
    At<unsigned>(TextLabels) = 76;
    At<unsigned>(TextLabels, 4) = 79;
    At<unsigned>(TextButtonCount) = 1;
    session.initialized = true;
    return result;
}

// 前の版で名前だけを変えた村では、住民の記録にもっと古い名前が残る。番号が本人・自分の村の物から集める。
// 庭の全体が読み書きできると確かめた後に呼ぶ。
void AddRemembered(OldNames &old, std::uint16_t resident, std::uint16_t town, const Name &accepted) {
    for (unsigned i = 0; i < 10; ++i) {
        const Address villager = session.garden + Villagers + i * VillagerSize;
        const auto &home = At<NamedId>(villager);
        if (!resident && home.id == town) old.Add(home.name, accepted);
        for (unsigned k = 0; k < 16; ++k) {
            const Address memory = villager + Memories + k * MemorySize;
            const auto &person = At<NamedId>(memory), &from = At<NamedId>(memory, sizeof(NamedId));
            if (!person.id || from.id != town) continue;
            if (!resident) old.Add(from.name, accepted);
            else if (person.id == resident) old.Add(person.name, accepted);
        }
    }
}
// 手紙や住民の記録など、庭のデータにある写し。ゲームは番号と名前の両方で本人や村を探す。
void RenameGarden(std::uint16_t id, const OldNames &old, const Name &accepted) {
    RenameCopies(reinterpret_cast<std::uint16_t *>(session.garden), GardenSize / sizeof(std::uint16_t), id, old, accepted);
}
bool CommitName() {
    if (stopping.Get() || !EditingEnabled() || !OwnStill() || !NativeNameBuffer()) return false;
    Name input{}, accepted{};
    if (!Load(NameBuffer, input) || !AcceptedName(At<unsigned>(TextResult), input, At<std::uint16_t>(TextLimit), accepted))
        return false;
    NamedId playerNow{};
    if (!Load(session.owner + PlayerId, playerNow) || playerNow != session.player) return false;
    // 旅先の庭は訪問先のもの。その時は本人の写しだけを編集する。
    const bool away = owner_check::Cached(session.owner);
    if (!away && !Writable(session.garden, GardenSize)) return false;
    OldNames old;
    if (session.field == Field::Player) {
        NamedId home{};
        if (!Load(session.owner + PlayerTownId, home) || !Writable(session.owner + PlayerId + 2, sizeof(Name)) ||
            !UpdateName(playerNow, session.player, accepted) || !OwnStill() || stopping.Get() || !EditingEnabled()) return false;
        std::memcpy(reinterpret_cast<void *>(session.owner + PlayerId + 2), playerNow.name.data(), sizeof(Name));
        if (!away && playerNow.id && home.id) {
            old.Add(session.player.name, accepted);
            AddRemembered(old, playerNow.id, home.id, accepted);
            RenameGarden(playerNow.id, old, accepted);
        }
        return true;
    }
    if (away) {
        NamedId localTown{};
        if (!Load(session.owner + PlayerTownId, localTown) ||
            !UpdateName(localTown, session.residentTown, accepted) ||
            !Writable(session.owner + PlayerTownId + 2, sizeof(Name)) ||
            !OwnStill() || stopping.Get() || !EditingEnabled()) return false;
        std::memcpy(reinterpret_cast<void *>(session.owner + PlayerTownId + 2), localTown.name.data(), sizeof(Name));
        return true;
    }
    NamedId townNow{}, residentNow{};
    if (!Load(session.garden + GardenTownId, townNow) || !Load(session.owner + PlayerTownId, residentNow) ||
        !Writable(session.owner + PlayerTownId + 2, sizeof(Name))) return false;
    // ゲームは番号と村名の両方で同じ村かを見る。ほかの住人の村名もそろえる。
    std::array<Address, 4> others{};
    for (unsigned i = 0; i < others.size(); ++i) {
        const Address resident = session.garden + offsetof(AcnlGardenSavePrefix, players) + i * sizeof(AcnlPlayerSave);
        if (resident == session.owner) continue;
        NamedId person{}, home{};
        if (!Load(resident + PlayerId, person) || !Load(resident + PlayerTownId, home)) return false;
        if (!LivesIn(person.id, home.id, townNow.id)) continue;
        old.Add(home.name, accepted);
        others[i] = resident;
    }
    old.Add(townNow.name, accepted);
    old.Add(residentNow.name, accepted);
    if (!UpdateTown(townNow, residentNow, session.town, session.residentTown, accepted) || !OwnStill() || stopping.Get() || !EditingEnabled()) return false;
    // 名前の欄だけ。住人の識別子・村ID・接尾辞の言語値は変更しない。
    std::memcpy(reinterpret_cast<void *>(session.garden + GardenTownId + 2), townNow.name.data(), sizeof(Name));
    std::memcpy(reinterpret_cast<void *>(session.owner + PlayerTownId + 2), residentNow.name.data(), sizeof(Name));
    for (const auto resident : others)
        if (resident) std::memcpy(reinterpret_cast<void *>(resident + PlayerTownId + 2), townNow.name.data(), sizeof(Name));
    AddRemembered(old, 0, townNow.id, accepted);
    RenameGarden(townNow.id, old, accepted);
    return true;
}
__attribute__((noinline)) int FinishName(Address self) {
    CallbackScope scope;
    auto &hook = HookContext::GetCurrent();
    if (!MatchName(self) || !At<std::uint8_t>(TextReady)) {
        const bool observe = self && memory::Readable(self, 36) && At<Address>(self) == NameVtable &&
            At<unsigned>(self, 8) == 10 && At<std::uint8_t>(TextReady) && nameFinishing && nameFinished;
        if (observe) nameFinishing(self);
        const int result = hook.OriginalFunction<int>(self);
        if (observe) nameFinished(self);
        return result;
    }
    // 元のmode0/1は結果を問わず保存してしまう。mode2では保存せず純正子の終了を通る。
    if (stopping.Get() || !EditingEnabled()) session.abort = true;
    if (!session.consumed) {
        const auto result = At<unsigned>(TextResult);
        if (!session.abort && result == 2 && (!session.initialized || !CommitName())) MarkFailure();
        session.consumed = true;
    }
    if (!At<Address>(self, 32)) { MarkFailure(); return 0; }
    const auto mode = At<unsigned>(self, 8);
    At<unsigned>(self, 8) = 2;
    const int ret = hook.OriginalFunction<int>(self);
    At<unsigned>(self, 8) = mode;
    return ret;
}
__attribute__((noinline)) void InitDate(Address self, unsigned a2, unsigned a3, unsigned a4) {
    CallbackScope scope;
    auto &hook = HookContext::GetCurrent();
    hook.OriginalFunction<void>(self, a2, a3, a4);
    const unsigned mode = DateRoute(session.field);
    if (!mode || !DateRequestMatches() || session.object || !self ||
        !memory::Readable(self, 11852) || At<Address>(self) != DateVtable || At<unsigned>(self, DateMode) != mode ||
        At<std::uint8_t>(self, 36) != mode) return;
    RememberDate(self);
    if (!session.actor.address) { MarkFailure(); return; }
    // 純正46の当画面を初期化後、所有中だけ次段へ進まない分岐にする。
    // mode50では左右の結果を直接通知し、時刻段と時計保存を実行しない。
    if (session.field == Field::RegistrationDate) At<unsigned>(self, DateMode) = 50;
    if (!DateListed(self)) { MarkFailure(); return; }
    if (stopping.Get() || !EditingEnabled()) { session.abort = true; return; }
    if (!OwnStill()) { MarkFailure(); return; }
    session.initialDate = InitialBirthday({session.month, session.day},
        {At<std::uint8_t>(self, DateOriginal + 4), At<std::uint8_t>(self, DateOriginal + 5)});
    // モード49の本体ユーザー生日を、住人の現在値で置き換える。直後の純正処理がラベルを作る。
    unsigned year = 2012, month = session.initialDate.month, day = session.initialDate.day;
    if (session.field == Field::RegistrationDate) {
        session.initialRegistered = InitialRegistrationDate(session.registered,
            {At<unsigned>(self, DateOriginal), At<std::uint8_t>(self, DateOriginal + 4), At<std::uint8_t>(self, DateOriginal + 5)});
        year = session.initialRegistered.year; month = session.initialRegistered.month; day = session.initialRegistered.day;
    }
    reinterpret_cast<int (*)(Address, int, int, int, int, int, int, int)>(MakeDate)(
        self + DateOriginal, year, month, day, 0, 0, 0, 0);
    // 同じ日付UIの46→47の段で使われる左右の純正ボタンへの再接続。
    reinterpret_cast<void (*)(Address)>(AttachBoth)(self + 10720);
    reinterpret_cast<int (*)(Address, int, int, const char *)>(ButtonLabels)(self + 11640, 76, 79, "SYS_2D_UI");
    reinterpret_cast<int (*)(Address, int, int, int)>(ButtonResults)(self + 11640, 0, 1, 0);
    At<std::uint16_t>(self, 11848) = 11;
    session.initialized = true;
}
// 純正ロードの末尾では日付カウンタとラベルが確定する。
// その後、捕捉済の自己actorだけを同じ純正更新関数で同期させる。
__attribute__((noinline)) int LoadDate(Address self) {
    CallbackScope scope;
    auto &hook = HookContext::GetCurrent();
    const int result = hook.OriginalFunction<int>(self);
    if (!MatchDate(self) || !session.initialized || session.dateDisplayed || session.abort || stopping.Get() || !EditingEnabled() || !OwnStill())
        return result;
    if (!SameActor(session.actor, ReadActor(self, DateVtable, DateProfile)) || !DateListed(self)) return result;
    const auto date = session.field == Field::RegistrationDate ? session.initialRegistered :
        RegistrationDate{2012, session.initialDate.month, session.initialDate.day};
    At<unsigned>(self, DateYear) = date.year;
    At<unsigned>(self, DateMonth) = date.month;
    At<unsigned>(self, DateDay) = date.day;
    reinterpret_cast<int (*)(Address)>(DateYearLabel)(self);
    reinterpret_cast<int (*)(Address)>(DateMonthLabel)(self);
    reinterpret_cast<int (*)(Address)>(DateDayLabel)(self);
    reinterpret_cast<int (*)(Address)>(DateWeekLabel)(self);
    session.dateDisplayed = true;
    return result;
}
__attribute__((noinline)) int FinishDate(Address self) {
    CallbackScope scope;
    auto &hook = HookContext::GetCurrent();
    if (!MatchDate(self)) return hook.OriginalFunction<int>(self);
    // アニメ・背景の待ち条件は元の関数と同じ。この時点だけ日付の保存・退場へ進む。
    const bool ready = reinterpret_cast<UiAnim_IsFinished_t>(UiAnim_IsFinished_addr)(
        reinterpret_cast<const UiAnim *>(self + 1364)) &&
        !reinterpret_cast<int (*)(Address)>(DateBgBusy)(self + 8336);
    if (!ready) return hook.OriginalFunction<int>(self);
    const unsigned result = At<std::uint8_t>(g_MenuInputResult_addr);
    NamedId current{};
    if (stopping.Get() || !EditingEnabled()) session.abort = true;
    if (session.field == Field::RegistrationDate) {
        std::uint32_t currentDate = 0, accepted = 0;
        const bool apply = !session.abort && !session.consumed && session.initialized && session.dateDisplayed && OwnStill() &&
            Load(session.owner + PlayerId, current) && current == session.player &&
            Load(session.owner + RegisteredDate, currentDate) && Writable(session.owner + RegisteredDate, sizeof(currentDate)) &&
            AcceptRegistrationDate(result, {At<unsigned>(self, DateYear), At<unsigned>(self, DateMonth), At<unsigned>(self, DateDay)},
                                   session.registered, currentDate, accepted);
        session.consumed = true;
        session.closing = true;
        if (apply && !stopping.Get() && EditingEnabled())
            std::memcpy(reinterpret_cast<void *>(session.owner + RegisteredDate), &accepted, sizeof(accepted));
        else if (result == 1 && !session.abort) MarkFailure();
        // mode50 はゲームの時刻セットへ進まず、共通の退場処理だけ通る。
        const int ret = hook.OriginalFunction<int>(self);
        reinterpret_cast<int (*)(Address)>(Destroy)(self);
        return ret;
    }
    const bool apply = !session.abort && !session.consumed && session.initialized && OwnStill() &&
        AcceptBirthday(result, At<unsigned>(self, DateMonth), At<unsigned>(self, DateDay)) &&
        Load(session.owner + PlayerId, current) && current == session.player &&
        Writable(session.owner + Birth, 2) && At<std::uint8_t>(session.owner, Birth) == session.month &&
        At<std::uint8_t>(session.owner, Birth + 1) == session.day;
    session.consumed = true;
    session.closing = true;
    if (apply && !stopping.Get() && EditingEnabled()) return hook.OriginalFunction<int>(self); // 純正の月日正規化・保存・破棄
    if (stopping.Get() || !EditingEnabled()) session.abort = true;
    if (result == 1 && !session.abort) MarkFailure();
    // 取消・所有者不一致では、49の無条件保存を経由させず、純正のアニメ解除等を実行してから破棄する。
    At<unsigned>(self, DateMode) = 50;
    const int ret = hook.OriginalFunction<int>(self);
    At<unsigned>(self, DateMode) = 49;
    reinterpret_cast<int (*)(Address)>(Destroy)(self);
    return ret;
}
const HookSpec nameHooks[] = {
    {{NameInit, 32, 0x71905ECB}, Addr(InitName), HookKind::Mitm},
    {{NameFinish, 32, 0x49BF6A3F}, Addr(FinishName), HookKind::Mitm},
};
const HookSpec dateHooks[] = {
    {{DateInit, 32, 0xD2A978E9}, Addr(InitDate), HookKind::Mitm},
    {{DateLoad, 32, 0xF4FC160A}, Addr(LoadDate), HookKind::Mitm},
    {{DateFinish, 32, 0xC51D57E4}, Addr(FinishDate), HookKind::Mitm},
};
HookBatch nameBatch(NativeHookBackend(), nameHooks), dateBatch(NativeHookBackend(), dateHooks);
constexpr CodeCheck common[] = {
    {Save_GetCurrentPlayer_addr, 32, 0x1DE4E47E}, {vc_PLAYER_2_PPOFFSET_addr, 32, 0xCDCFADBB},
    {Destroy, 32, 0xD68466AC}, {NoDestroyCallback, 4, 0xEA0B21DE},
    {0x0051F4D8, 32, 0x33B3AE87}, {0x005200E0, 32, 0x514D4814}, {0x0051FA90, 32, 0xE814A216},
};
constexpr CodeCheck nameChecks[] = {
    {NameOpen, 32, 0xF2F0D229}, {NameClose, 32, 0xE239ADB6}, {ResetTextLabels, 32, 0x5CC478EF},
    {NameWait, 32, 0x3FFF4270}, {0x00522D68, 32, 0x1F48C5E2}, {0x00509594, 32, 0xECAF181B},
    {SetText, 32, 0x5B0CA056}, {SetCursor, 32, 0x3E2A49B0},
};
constexpr CodeCheck dateChecks[] = {
    {DateOpen, 32, 0x086C47FD}, {MakeDate, 32, 0x4D3FD495}, {AttachBoth, 32, 0x4799DFDD},
    {ButtonLabels, 32, 0x2D79A8AC}, {ButtonResults, 32, 0x22066718}, {0x006D10A8, 32, 0x2125EF78},
    {UiAnim_IsFinished_addr, 32, 0x3C4C1D65}, {DateBgBusy, 32, 0x6EE28ED3},
    {DateYearLabel, 32, 0x2ED352C4}, {DateMonthLabel, 32, 0xABA87176},
    {DateDayLabel, 32, 0xB1CBB2C9}, {DateWeekLabel, 32, 0xEBC5016D},
    // 自己の登録日画面だけが使用する決定・退場と本人カードの読込元。
    {0x0028B8AC, 32, 0x08EAF2A7}, {0x0028CBB8, 32, 0x0C82E7DF}, {0x0028C748, 32, 0x17B55853},
    {0x006ADC04, 32, 0xFCC2ABD2}, {0x0025B8E8, 32, 0x9359590F},
};
void RestoreNameSettings() {
    Address name = 0, keyboard = 0, list = 0;
    std::uint8_t state = 0;
    if (session.configured && Load(g_MenuOpenState_addr, state) && state == 1 &&
        Load(g_MenuScreenListHead_addr, list) && !list && Load(NameObject, name) && Load(g_BsSkb_addr, keyboard) && !keyboard &&
        (!name || (name == session.object && SameActor(session.actor, ReadActor(name, NameVtable, NameProfile)))) &&
        !SameActor(session.keyboard, ReadActor(session.keyboard.address, KeyboardVtable, KeyboardProfile))) {
        // 自分が設定した値がまだ残る時だけ戻す。他の入力画面の設定を上書きしない。
        if (Writable(TextSeed, sizeof(Address)) && At<Address>(TextSeed) == NameBuffer) {
            At<Address>(TextSeed) = session.seed;
            if (Writable(TextSeedOffset, sizeof(int)) && At<int>(TextSeedOffset) == 0)
                At<int>(TextSeedOffset) = session.seedOffset;
        }
        if (Writable(TextButtonCount, sizeof(unsigned)) && At<unsigned>(TextButtonCount) == 1)
            At<unsigned>(TextButtonCount) = session.buttons;
        if (Writable(TextLabels, 3 * sizeof(unsigned)) && At<unsigned>(TextLabels) == 76 && At<unsigned>(TextLabels, 4) == 79)
            for (unsigned i = 0; i < session.labels.size(); ++i) At<unsigned>(TextLabels, 4 * i) = session.labels[i];
    }
}
PollResult Finished() {
    RestoreNameSettings();
    const auto result = session.failed ? PollResult::Failed : PollResult::Finished;
    session = {};
    return result;
}
void CancelOwned() {
    if (!session.abort || session.closing) return;
    if (NameField()) {
        if (!MatchName(session.object) || !SameActor(session.actor, ReadActor(session.object, NameVtable, NameProfile))) return;
        const Address keyboard = At<Address>(session.object, 32);
        if (keyboard && keyboard == At<Address>(g_BsSkb_addr) &&
            SameActor(session.keyboard, ReadActor(keyboard, KeyboardVtable, KeyboardProfile))) CloseBottomKeyboard();
        // 子生成の失敗時だけ。普通の子は純正の取消消費を待つ。
        if (!keyboard && At<Address>(NameObject) == session.object && At<std::uint32_t>(session.object, 20) == NameFinish) {
            reinterpret_cast<int (*)()>(NameClose)();
            session.closing = true;
        }
    } else if (!session.object && CancelQueuedDate()) {
        return;
    } else if (MatchDate(session.object) && DateListed(session.object) &&
        SameActor(session.actor, ReadActor(session.object, DateVtable, DateProfile))) {
        At<std::uint8_t>(g_MenuInputResult_addr) = 0;
        reinterpret_cast<int (*)(Address)>(Destroy)(session.object);
        session.closing = true;
    }
}
// 呼出元がゲームとコールバックを停止した後の最終手段。
void StopNativeSession() {
    if (!Busy()) return;
    session.abort = true;
    if (NameField()) {
        // 531の+32でつながる574は別のnative process。各々を捕捉時のIDで特定する。
        Neutralize(session.actor, NameVtable, NameProfile, 8);
        Address active = 0, keyboard = 0;
        if (Load(NameObject, active) && (!active || active == session.actor.address)) {
            if (Load(g_BsSkb_addr, keyboard) && (!keyboard || keyboard == session.keyboard.address))
                MarkDestroy(session.keyboard, KeyboardVtable, KeyboardProfile);
            MarkDestroy(session.actor, NameVtable, NameProfile);
        } else if (SameActor(session.actor, ReadActor(session.actor.address, NameVtable, NameProfile)) &&
            Writable(session.actor.address + 20, 8) && At<Address>(session.actor.address, 20) == NameFinish &&
            !At<unsigned>(session.actor.address, 24)) {
            // すでに別の名前親が公開済みなら、自分の破棄でその大域を消さない。
            // 古い親だけ純正の終了待ちへ移し、別の子の結果処理を呼ばせない。
            At<Address>(session.actor.address, 20) = NameWait;
        }
        RestoreNameSettings();
    } else if (!CancelQueuedDate()) {
        const auto actor = session.object ? session.actor : PendingDateActor();
        Neutralize(actor, DateVtable, DateProfile, DateMode);
        MarkDestroy(actor, DateVtable, DateProfile);
    }
    session = {};
    openingName = false;
}
} // namespace

bool SeedNativeName(const std::uint16_t *text, unsigned length) {
    if (!text || length >= 17 || !NativeNameBuffer() || length > At<std::uint16_t>(TextLimit) ||
        !Writable(TextSeed, sizeof(Address)) || !Writable(TextSeedOffset, sizeof(int))) return false;
    std::array<std::uint16_t, 17> seed{};
    unsigned count = 0;
    for (; count < length && text[count]; ++count) seed[count] = text[count];
    std::memcpy(reinterpret_cast<void *>(NameBuffer), seed.data(), sizeof(seed));
    At<Address>(TextSeed) = NameBuffer;
    // 子のTextManager生成が先行しても、「初期値なし」へ戻らないよう明示する。
    At<int>(TextSeedOffset) = 0;
    // 子の生成中に初期文字列がすでに適用された時は、同じTextManagerにも反映する。
    // 未適用時はラインレイアウトがまだ未初期化なので、純正の後段処理に任せる。
    Address manager = 0;
    if (Load(TextManagerPtr, manager) && memory::IsHeapPointer(manager) && Writable(manager, 160) &&
        At<Address>(manager) == TextManagerVtable && At<Address>(manager, 16) == NameBuffer &&
        At<unsigned>(manager, 12) == At<std::uint16_t>(TextLimit) &&
        (At<std::uint8_t>(manager, 150) || At<std::uint8_t>(manager, 152))) {
        reinterpret_cast<int (*)(Address, const std::uint16_t *, int)>(SetText)(manager, seed.data(), count);
        reinterpret_cast<int (*)(Address, int, int, int)>(SetCursor)(manager, count, 1, 1);
    }
    return true;
}
bool SetNameObserver(NameObserver started, NameObserver finishing, NameObserver finished) {
    if ((started || finishing || finished) && (!namesReady || stopping.Get() || !started || !finishing || !finished)) return false;
    nameStarted = started; nameFinishing = finishing; nameFinished = finished;
    return true;
}
bool Wire() {
    if (namesReady || datesReady) return !stopping.Get();
    stopping.Set(false);
    if (!VerifyNative(common)) return false;
    namesReady = VerifyNative(nameChecks) && nameBatch.Wire() == Result::Ok;
    datesReady = VerifyNative(dateChecks) && dateBatch.Wire() == Result::Ok;
    return namesReady || datesReady;
}
void RequestShutdown() { stopping.Set(); }
void Shutdown() {
    RequestShutdown();
    StopNativeSession();
    // Busyか否かに関わらずnative側へ引き渡して解除する。二重呼出しも安全。
    nameStarted = nameFinishing = nameFinished = nullptr;
    nameBatch.ShutdownStopped(); dateBatch.ShutdownStopped();
    namesReady = datesReady = false;
}
bool Supports(Field field) {
    return !stopping.Get() && (DateRoute(field) ? datesReady : (field == Field::Town || field == Field::Player) && namesReady);
}
bool Busy() { return session.field != Field::None; }
bool Begin(Field field, Address localPlayer) {
    if (stopping.Get() || !EditingEnabled() || !Supports(field) || Busy() || !MenuIdle() || At<Address>(NameObject)) return false;
    const Address garden = At<Address>(g_GardenSaveBasePtr_addr);
    if (!Own(localPlayer, garden)) return false;
    Session next{};
    next.field = field; next.owner = localPlayer; next.garden = garden; next.room = clock::Room();
    if (!Load(localPlayer + PlayerId, next.player)) return false;
    if (field == Field::Town) {
        if (!Load(localPlayer + PlayerTownId, next.residentTown)) return false;
        if (owner_check::Cached(localPlayer)) next.town = next.residentTown;
        else if (!Load(garden + GardenTownId, next.town) || next.town.id != next.residentTown.id) return false;
    }
    if (field == Field::Birthday && (!Load(localPlayer + Birth, next.month) ||
        !Load(localPlayer + Birth + 1, next.day))) return false;
    if (field == Field::RegistrationDate && !Load(localPlayer + RegisteredDate, next.registered)) return false;
    if (!DateRoute(field) && !NativeNameBuffer()) return false;
    if (stopping.Get() || !EditingEnabled()) return false;
    if (DateRoute(field)) {
        ActorToken existing;
        if (!FindDateActor(existing, DateRoute(field)) || existing.address || !Load(RequestedTitle, next.oldTitle) ||
            !Load(g_MenuInputResult_addr, next.oldMenuResult)) return false;
    }
    if (stopping.Get() || !EditingEnabled()) return false;
    session = next;
    if (DateRoute(field)) {
        if (reinterpret_cast<int (*)(int, int)>(DateOpen)(DateRoute(field), 79)) {
            session.dateRequested = true;
            At<std::uint8_t>(g_MenuInputResult_addr) = 2; // 以前の画面の決定値を使わない。
            return true;
        }
    } else {
        openingName = true;
        const bool opened = reinterpret_cast<int (*)(unsigned)>(NameOpen)(NameMode()) != 0;
        openingName = false;
        if (!opened) {
            if (session.object || session.configured) { MarkFailure(); return true; }
            session = {};
            return false;
        }
        if (!session.object && At<Address>(NameObject)) RememberName(At<Address>(NameObject));
        if (session.object && session.object == At<Address>(NameObject)) return true;
        if (session.object || session.configured) { MarkFailure(); return true; }
    }
    session = {};
    return false;
}
PollResult Step() {
    if (!Busy()) return PollResult::Failed;
    if (stopping.Get() || !EditingEnabled()) session.abort = true;
    if (!OwnStill() && !session.closing) MarkFailure();
    CancelOwned();
    if (NameField()) {
        if (!At<Address>(NameObject) && MenuIdle()) {
            if (!session.consumed && !session.abort) session.failed = true;
            return Finished();
        }
        if (session.closing) {
            if (!At<Address>(NameObject) && MenuIdle()) return Finished();
        } else if (MatchName(session.object)) {
            if (At<Address>(NameObject) == session.object && At<std::uint8_t>(session.object, 28) &&
                SameActor(session.actor, ReadActor(session.object, NameVtable, NameProfile))) {
                if (!session.consumed) session.failed = true;
                reinterpret_cast<int (*)()>(NameClose)();
                session.closing = true;
            }
        } else if (!At<Address>(NameObject) && MenuIdle()) {
            session.failed = true; return Finished();
        }
    } else {
        if (session.object && MenuIdle()) {
            if (!session.consumed && !session.abort) session.failed = true;
            return Finished();
        }
        if (!session.object && MenuIdle()) {
            // 受理済み要求はstate2、作成中はstate3。idleに戻れば要求は消えている。
            if (!session.abort) session.failed = true;
            return Finished();
        }
    }
    return PollResult::Pending;
}
void Abort() { if (Busy()) { session.abort = true; CancelOwned(); } }
#else
bool SeedNativeName(const std::uint16_t *, unsigned) { return false; }
bool SetNameObserver(NameObserver, NameObserver, NameObserver) { return false; }
bool Wire() { return false; }
void RequestShutdown() {}
void Shutdown() {}
bool Supports(Field) { return false; }
bool Busy() { return false; }
bool Begin(Field, std::uintptr_t) { return false; }
PollResult Step() { return PollResult::Failed; }
void Abort() {}
#endif
} // namespace gohan::game::card::registration