#include "game/pocket_discard.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/pocket_discard_rules.hpp"
#include "game/pocket_screen.hpp"
#include <cstring>

namespace gohan::game::pocket_discard {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// 包装紙を使うと、持ち物の画面は下の 3 つを書いて閉じ、メニューの本体が選ぶ画面を開く。
constexpr Address Command = 0x00949D27;     // メニューの本体への命令。2 選ぶ画面を開く、5 持ち物へ戻る。読まれると 0
constexpr Address Refused = 0x00949D42;     // 選べない枠（ビット）
constexpr Address Chosen = 0x00949D44;      // 複数選択で決まった枠（ビット）
constexpr Address ChangeState = 0x00815E8C; // (状態の置き場, 関数, 0) 画面の状態を替える
constexpr std::uint8_t OpenChooser = 2, BackToPocket = 5, HideTabs = 7, Deciding = 2, Decided = 1;
constexpr unsigned ScreenState = 164, TabObject = 480, TabIndex = 6427;
constexpr std::uint32_t Leaving = 0x20;
constexpr unsigned Slots = 16;
constexpr std::uint16_t EmptyItem = 0x7FFE;
// 選ぶ画面を開く所は「包む物を 1 つ選ぶ」で決め打ち。開く間だけ「どれを捨てる？を複数」に替える。引数の並びは同じ。
const PatchWord words[] = {{0x001A1358, 0xE3A0102A, 0xDD555B78},  // mov r1, #43 → #42
                           {0x001A1370, 0xEB14C6DE, 0x9DC8BDEF}}; // 1 つだけ選ぶ → 複数選ぶ
PatchSet chooser(NativePatchMemory(), words);
constexpr CodeCheck Checks[] = {{0x001A1340, 24, 0x71E64F63}, {0x001A135C, 20, 0x3A145F29}, {0x001A1374, 32, 0xFE9A4668}, {0x006D2EF0, 80, 0xC816AEAB},
                                {0x0019D3FC, 40, 0x16D43493}, {0x001A0998, 40, 0x896B9245}, {0x001A0C0C, 60, 0xEA5469BB}, {0x002B0488, 40, 0x0774F315},
                                {ChangeState, 40, 0x3BA4B086}};
bool ready = false;
Flow flow;
const void *player = nullptr;
std::uint16_t taken = 0;
std::uint32_t items[Slots]{}; // 決めた時の品。戻る間に替わっていたら捨てない

template <class T> T &At(Address address) { return *reinterpret_cast<T *>(address); }
const AcnlPlayerInventoryFinanceF010 *Player() {
    const auto at = reinterpret_cast<Address>(reinterpret_cast<AcnlPlayerInventoryFinanceF010 *(*)()>(Save_GetCurrentPlayer_addr)());
    return memory::IsHeapPointer(at) ? reinterpret_cast<const AcnlPlayerInventoryFinanceF010 *>(at) : nullptr;
}
void CopyItems(std::uint32_t (&out)[Slots]) {
    static_assert(sizeof(items) == sizeof(AcnlPlayerInventoryFinanceF010::pocket));
    if (const auto *p = Player()) std::memcpy(out, p->pocket, sizeof(out));
}
bool Waiting(const BsMenuItem *s) { return s && s->state_calc_fn == BsMenuItem_WaitInput_Calc_addr && !s->state_calc_adj; }
// 下のタブが「持ち物」の時だけ、メニューの本体は上の命令を読む。
bool PocketTab() {
    const Address manager = At<const std::uint32_t>(g_BsMenuMgr_addr);
    if (!memory::IsHeapPointer(manager) || !memory::Readable(manager + TabObject, 4)) return false;
    const Address tab = At<const std::uint32_t>(manager + TabObject);
    return memory::IsHeapPointer(tab) && memory::Readable(tab + TabIndex, 1) && At<const std::uint8_t>(tab + TabIndex) == 0;
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks) && chooser.Wire() == Result::Ok; }
bool Busy() { return flow.Now() != Phase::Off; }
bool Start(BsMenuItem *screen) {
    const auto *p = Player();
    if (!ready || Busy() || !p || !Waiting(screen) || At<const std::uint8_t>(Command) || !PocketTab()) return false;
    std::uint16_t empty = 0;
    for (unsigned i = 0; i < Slots; ++i) if ((p->pocket[i].id & 0x7FFF) == EmptyItem) empty |= std::uint16_t(1u << i);
    if (empty == 0xFFFF || chooser.Set(true) != Result::Ok) return false;
    player = p;
    taken = 0;
    At<std::uint16_t>(Refused) = empty;
    At<std::uint8_t>(g_BsMenuTabCommand_addr) = HideTabs;
    At<std::uint8_t>(Command) = OpenChooser;
    reinterpret_cast<void (*)(void *, Address, int)>(ChangeState)(reinterpret_cast<std::uint8_t *>(screen) + ScreenState, BsMenuItem_CloseUpdate_addr, 0);
    flow.Start();
    return true;
}
std::uint16_t Step() {
    if (!Busy()) return 0;
    const std::uint8_t result = At<const std::uint8_t>(g_MenuInputResult_addr);
    Seen s;
    s.asked = At<const std::uint8_t>(Command) == OpenChooser;
    s.screen = At<const std::uint32_t>(g_MenuScreenListHead_addr) != 0;
    s.deciding = result == Deciding;
    s.chosen = result == Decided;
    s.leaving = (At<const std::uint32_t>(vc_MENU_FLAGS_addr) & Leaving) != 0;
    s.pocket = Waiting(ActivePocketScreen());
    switch (flow.Step(s)) {
    case Do::None: break;
    case Do::Restore: chooser.Set(false); break;
    case Do::Take:
        taken = At<const std::uint16_t>(Chosen);
        CopyItems(items);
        [[fallthrough]];
    case Do::Return: At<std::uint8_t>(Command) = BackToPocket; break;
    case Do::Throw: {
        std::uint32_t now[Slots]{};
        CopyItems(now);
        if (Player() != player) return 0;
        for (unsigned i = 0; i < Slots; ++i) if (now[i] != items[i]) taken &= std::uint16_t(~(1u << i));
        return taken;
    }
    case Do::Quit:
        chooser.Set(false);
        if (At<const std::uint8_t>(Command) == OpenChooser) At<std::uint8_t>(Command) = 0;
        break;
    }
    return 0;
}
void Shutdown() {
    chooser.Shutdown();
    flow = {};
    ready = false;
}
} // namespace gohan::game::pocket_discard
