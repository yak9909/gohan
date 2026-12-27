#include "game/card_register.hpp"
#include <cstddef>
#include <cstring>

#ifdef __arm__
#include "game/bottom_screen.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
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

#ifdef __arm__
namespace {
using namespace generated;
using Address = std::uintptr_t;
using CTRPluginFramework::HookContext;

constexpr unsigned PlayerId = 21926, PlayerTownId = 21948, Birth = 21972;
constexpr unsigned GardenTownId = 0x80 + 401720;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr Address NameObject = 0x0094A134, NameVtable = 0x008E7564, DateVtable = 0x008EA81C;
constexpr Address NameOpen = 0x001FE35C, NameClose = 0x001FE3B4;
constexpr Address NameInit = 0x001FE4F0, NameFinish = 0x001FE7D4;
constexpr Address NameBufferPtr = 0x0098D068, NameBufferCapacity = 0x0098D06C, NameBuffer = 0x0098D070;
constexpr Address TextSeed = 0x00958100, TextReady = 0x009580E1, TextResult = 0x00AD0278;
constexpr Address TextButtonCount = 0x00AD0144, TextLimit = 0x00AD0160;
constexpr Address TextLabels = 0x00986508, ResetTextLabels = 0x006D1A84;
constexpr Address DateOpen = 0x006D2304, DateInit = 0x0028B360, DateFinish = 0x0028C46C;
constexpr Address MakeDate = 0x002FD5E8, AttachBoth = 0x0022C2EC;
constexpr Address ButtonLabels = 0x00268DA4, ButtonResults = 0x00268CA0, DateBgBusy = 0x0076592C;
constexpr Address Destroy = 0x0051F4C0;
constexpr unsigned DateMode = 1596, DateOriginal = 1564, DateMonth = 1580, DateDay = 1584;

struct Session {
    Field field = Field::None;
    Address owner = 0, garden = 0, object = 0;
    unsigned room = 0, wait = 0;
    NamedId player{}, residentTown{}, town{};
    std::uint8_t month = 0, day = 0;
    std::array<unsigned, 3> labels{};
    Address seed = 0;
    unsigned buttons = 0;
    bool configured = false;
    bool initialized = false, consumed = false, closing = false, abort = false, failed = false;
};
Session session;
bool namesReady = false, datesReady = false, openingName = false;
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
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) && !thread && !offset && !size;
}
bool Own(Address owner, Address garden) {
    if (!owner || !garden || !memory::IsHeapPointer(owner) || !memory::IsHeapPointer(garden) ||
        !clock::Offline() || !IdleSave()) return false;
    const auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (slot >= 4 || At<Address>(g_GardenSaveBasePtr_addr) != garden ||
        owner != garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave)) return false;
    return Addr(player::LocalSave()) == owner &&
        Addr(reinterpret_cast<Save_GetCurrentPlayer_t>(Save_GetCurrentPlayer_addr)()) == owner;
}
bool OwnStill() {
    return session.room == clock::Room() && Own(session.owner, session.garden);
}
bool NameField() { return session.field == Field::Player || session.field == Field::Town; }
unsigned NameMode() { return session.field == Field::Town ? 1 : 0; }
bool MatchName(Address self) {
    return NameField() && self && self == session.object &&
        memory::Readable(self, 36) && At<Address>(self) == NameVtable && At<unsigned>(self, 8) == NameMode();
}
bool MatchDate(Address self) {
    return session.field == Field::Birthday && self && self == session.object &&
        memory::Readable(self, 11852) && At<Address>(self) == DateVtable && At<unsigned>(self, DateMode) == 49;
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
        if (Addr(node->actor) == self && memory::Readable(self, 37) && At<std::uint8_t>(self, 36) == 49) return true;
        node = node->next;
    }
    return false;
}
void MarkFailure() { session.failed = true; session.abort = true; }
// 531の初期化が作ったのは同じ574。文字種・制限は変えず、純正の2ボタンと初期文字列だけ選ぶ。
__attribute__((noinline)) std::uint64_t InitName(Address self) {
    auto &hook = HookContext::GetCurrent();
    const auto result = hook.OriginalFunction<std::uint64_t>(self);
    if (openingName && NameField() && !session.object && self && memory::Readable(self, 36) &&
        At<Address>(self) == NameVtable && At<unsigned>(self, 8) == NameMode()) session.object = self;
    if (!MatchName(self)) return result;
    if (!OwnStill() || !NativeNameBuffer() || !At<Address>(self, 32)) {
        MarkFailure(); return result;
    }
    const auto &seed = session.field == Field::Town ? session.town.name : session.player.name;
    // 初期化元も結果先もゲームの固定バッファ。9字欄と17字枠の境界を混同しない。
    Name initial{};
    const unsigned limit = At<std::uint16_t>(TextLimit);
    if (limit >= initial.size() || !limit) { MarkFailure(); return result; }
    for (unsigned i = 0; i < limit && seed[i]; ++i) initial[i] = seed[i];
    std::memset(reinterpret_cast<void *>(NameBuffer), 0, 34);
    std::memcpy(reinterpret_cast<void *>(NameBuffer), initial.data(), sizeof(initial));
    session.seed = At<Address>(TextSeed);
    session.buttons = At<unsigned>(TextButtonCount);
    for (unsigned i = 0; i < session.labels.size(); ++i) session.labels[i] = At<unsigned>(TextLabels, 4 * i);
    session.configured = true;
    At<Address>(TextSeed) = NameBuffer;
    // 登録時の文字種・タイトルのまま、同じキーボードの取消/決定の2ボタン構成を選ぶ。
    reinterpret_cast<void *(*)()>(ResetTextLabels)();
    At<unsigned>(TextLabels) = 76;
    At<unsigned>(TextLabels, 4) = 79;
    At<unsigned>(TextButtonCount) = 1;
    session.initialized = true;
    return result;
}

bool CommitName() {
    if (!OwnStill() || !NativeNameBuffer()) return false;
    Name input{}, accepted{};
    if (!Load(NameBuffer, input) || !AcceptedName(At<unsigned>(TextResult), input, At<std::uint16_t>(TextLimit), accepted))
        return false;
    NamedId playerNow{};
    if (!Load(session.owner + PlayerId, playerNow) || playerNow != session.player) return false;
    if (session.field == Field::Player) {
        if (!Writable(session.owner + PlayerId + 2, sizeof(Name)) ||
            !UpdateName(playerNow, session.player, accepted) || !OwnStill()) return false;
        std::memcpy(reinterpret_cast<void *>(session.owner + PlayerId + 2), playerNow.name.data(), sizeof(Name));
        return true;
    }
    NamedId townNow{}, residentNow{};
    if (!Load(session.garden + GardenTownId, townNow) || !Load(session.owner + PlayerTownId, residentNow) ||
        !Writable(session.garden + GardenTownId + 2, sizeof(Name)) ||
        !Writable(session.owner + PlayerTownId + 2, sizeof(Name)) ||
        !UpdateTown(townNow, residentNow, session.town, session.residentTown, accepted) || !OwnStill()) return false;
    // 通常登録と同じ2つの欄だけ。住人の識別子・村ID・接尾辞の言語値、他の住人の記録は変更しない。
    std::memcpy(reinterpret_cast<void *>(session.garden + GardenTownId + 2), townNow.name.data(), sizeof(Name));
    std::memcpy(reinterpret_cast<void *>(session.owner + PlayerTownId + 2), residentNow.name.data(), sizeof(Name));
    return true;
}
__attribute__((noinline)) int FinishName(Address self) {
    auto &hook = HookContext::GetCurrent();
    if (!MatchName(self) || !At<std::uint8_t>(TextReady)) return hook.OriginalFunction<int>(self);
    // 元のmode0/1は結果を問わず保存してしまう。mode2では保存せず純正子の終了を通る。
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
    auto &hook = HookContext::GetCurrent();
    hook.OriginalFunction<void>(self, a2, a3, a4);
    if (session.field != Field::Birthday || session.object || !self ||
        !memory::Readable(self, 11852) || At<Address>(self) != DateVtable || At<unsigned>(self, DateMode) != 49 ||
        At<std::uint8_t>(self, 36) != 49) return;
    session.object = self;
    if (!DateListed(self) || !OwnStill() || !ValidBirthday(session.month, session.day)) { MarkFailure(); return; }
    // モード49の本体ユーザー生日を、住人の現在値で置き換える。直後の純正処理がラベルを作る。
    reinterpret_cast<int (*)(Address, int, int, int, int, int, int, int)>(MakeDate)(
        self + DateOriginal, 2012, session.month, session.day, 0, 0, 0, 0);
    // 同じ日付UIの46→47の段で使われる左右の純正ボタンへの再接続。
    reinterpret_cast<void (*)(Address)>(AttachBoth)(self + 10720);
    reinterpret_cast<int (*)(Address, int, int, const char *)>(ButtonLabels)(self + 11640, 76, 79, "SYS_2D_UI");
    reinterpret_cast<int (*)(Address, int, int, int)>(ButtonResults)(self + 11640, 0, 1, 0);
    At<std::uint16_t>(self, 11848) = 11;
    session.initialized = true;
}
__attribute__((noinline)) int FinishDate(Address self) {
    auto &hook = HookContext::GetCurrent();
    if (!MatchDate(self)) return hook.OriginalFunction<int>(self);
    // アニメ・背景の待ち条件は元の関数と同じ。この時点だけ日付の保存・退場へ進む。
    const bool ready = reinterpret_cast<UiAnim_IsFinished_t>(UiAnim_IsFinished_addr)(
        reinterpret_cast<const UiAnim *>(self + 1364)) &&
        !reinterpret_cast<int (*)(Address)>(DateBgBusy)(self + 8336);
    if (!ready) return hook.OriginalFunction<int>(self);
    const unsigned result = At<std::uint8_t>(g_MenuInputResult_addr);
    NamedId current{};
    const bool apply = !session.abort && !session.consumed && session.initialized && OwnStill() &&
        AcceptBirthday(result, At<unsigned>(self, DateMonth), At<unsigned>(self, DateDay)) &&
        Load(session.owner + PlayerId, current) && current == session.player &&
        Writable(session.owner + Birth, 2) && At<std::uint8_t>(session.owner, Birth) == session.month &&
        At<std::uint8_t>(session.owner, Birth + 1) == session.day;
    session.consumed = true;
    session.closing = true;
    if (apply) return hook.OriginalFunction<int>(self); // 純正の月日正規化・保存・破棄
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
    {{DateFinish, 32, 0xC51D57E4}, Addr(FinishDate), HookKind::Mitm},
};
HookBatch nameBatch(NativeHookBackend(), nameHooks), dateBatch(NativeHookBackend(), dateHooks);
constexpr CodeCheck common[] = {
    {Save_GetCurrentPlayer_addr, 32, 0x1DE4E47E}, {vc_PLAYER_2_PPOFFSET_addr, 32, 0xCDCFADBB},
    {Destroy, 32, 0xD68466AC},
};
constexpr CodeCheck nameChecks[] = {
    {NameOpen, 32, 0xF2F0D229}, {NameClose, 32, 0xE239ADB6}, {ResetTextLabels, 32, 0x5CC478EF},
};
constexpr CodeCheck dateChecks[] = {
    {DateOpen, 32, 0x086C47FD}, {MakeDate, 32, 0x4D3FD495}, {AttachBoth, 32, 0x4799DFDD},
    {ButtonLabels, 32, 0x2D79A8AC}, {ButtonResults, 32, 0x22066718},
    {UiAnim_IsFinished_addr, 32, 0x3C4C1D65}, {DateBgBusy, 32, 0x6EE28ED3},
};
PollResult Finished() {
    if (session.configured && !At<Address>(g_BsSkb_addr)) {
        // 自分が設定した値がまだ残る時だけ戻す。他の入力画面の設定を上書きしない。
        if (At<Address>(TextSeed) == NameBuffer) At<Address>(TextSeed) = session.seed;
        if (At<unsigned>(TextButtonCount) == 1) At<unsigned>(TextButtonCount) = session.buttons;
        if (At<unsigned>(TextLabels) == 76 && At<unsigned>(TextLabels, 4) == 79)
            for (unsigned i = 0; i < session.labels.size(); ++i) At<unsigned>(TextLabels, 4 * i) = session.labels[i];
    }
    const auto result = session.failed ? PollResult::Failed : PollResult::Finished;
    session = {};
    return result;
}
void CancelOwned() {
    if (!session.abort || session.closing) return;
    if (NameField()) {
        if (!MatchName(session.object)) return;
        const Address keyboard = At<Address>(session.object, 32);
        if (keyboard && keyboard == At<Address>(g_BsSkb_addr)) CloseBottomKeyboard();
        // 子生成の失敗時だけ。普通の子は純正の取消消費を待つ。
        if (!keyboard && At<Address>(NameObject) == session.object && At<std::uint32_t>(session.object, 20) == NameFinish) {
            reinterpret_cast<int (*)()>(NameClose)();
            session.closing = true;
        }
    } else if (MatchDate(session.object) && DateListed(session.object)) {
        At<std::uint8_t>(g_MenuInputResult_addr) = 0;
        reinterpret_cast<int (*)(Address)>(Destroy)(session.object);
        session.closing = true;
    }
}
} // namespace

bool Wire() {
    if (namesReady || datesReady) return true;
    if (!VerifyNative(common)) return false;
    namesReady = VerifyNative(nameChecks) && nameBatch.Wire() == Result::Ok;
    datesReady = VerifyNative(dateChecks) && dateBatch.Wire() == Result::Ok;
    return namesReady || datesReady;
}
void Shutdown() {
    // 呼出元がAbort→Stepで排出してから解除する。表示中の元の無条件保存へ戻さない。
    if (Busy()) { session.abort = true; return; }
    nameBatch.Shutdown(); dateBatch.Shutdown();
    namesReady = datesReady = false;
}
bool Supports(Field field) {
    return field == Field::Birthday ? datesReady : (field == Field::Town || field == Field::Player) && namesReady;
}
bool Busy() { return session.field != Field::None; }
bool Begin(Field field, Address localPlayer) {
    if (!Supports(field) || Busy() || !MenuIdle() || At<Address>(NameObject)) return false;
    const Address garden = At<Address>(g_GardenSaveBasePtr_addr);
    if (!Own(localPlayer, garden)) return false;
    Session next{};
    next.field = field; next.owner = localPlayer; next.garden = garden; next.room = clock::Room();
    if (!Load(localPlayer + PlayerId, next.player)) return false;
    if (field == Field::Town && (!Load(localPlayer + PlayerTownId, next.residentTown) ||
        !Load(garden + GardenTownId, next.town) || next.town.id != next.residentTown.id)) return false;
    if (field == Field::Birthday && (!Load(localPlayer + Birth, next.month) ||
        !Load(localPlayer + Birth + 1, next.day) || !ValidBirthday(next.month, next.day))) return false;
    if (field != Field::Birthday && !NativeNameBuffer()) return false;
    session = next;
    if (field == Field::Birthday) {
        if (reinterpret_cast<int (*)(int, int)>(DateOpen)(49, 79)) {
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
        if (!session.object) session.object = At<Address>(NameObject);
        if (session.object && session.object == At<Address>(NameObject)) return true;
        if (session.object || session.configured) { MarkFailure(); return true; }
    }
    session = {};
    return false;
}
PollResult Step() {
    if (!Busy()) return PollResult::Failed;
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
            if (At<Address>(NameObject) == session.object && At<std::uint8_t>(session.object, 28)) {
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
        if (!session.object && MenuIdle() && ++session.wait > 180) {
            session.failed = true; return Finished();
        }
    }
    return PollResult::Pending;
}
void Abort() { if (Busy()) { session.abort = true; CancelOwned(); } }
#else
bool Wire() { return false; }
void Shutdown() {}
bool Supports(Field) { return false; }
bool Busy() { return false; }
bool Begin(Field, std::uintptr_t) { return false; }
PollResult Step() { return PollResult::Failed; }
void Abort() {}
#endif
} // namespace gohan::game::card::registration