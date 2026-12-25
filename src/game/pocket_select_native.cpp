#include "game/pocket_select.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/pocket_screen.hpp"

namespace gohan::game::pocket_select {
namespace {
using namespace generated;
using Screen = BsMenuItem;
using Address = std::uintptr_t;
// ゲームの「1 つだけ選ぶ」画面が、普段の持ち物の画面と同じ種類の枠に使う関数。
constexpr Address SetSlotSelected = 0x0026E7E4; // (枠の窓, 枠, 付ける) 印を付ける・消す
constexpr Address SlotNode = 0x0026FF88;        // (枠の窓, 枠) → 枠の部品
constexpr Address ClearDecision = 0x0026EFA0;   // (枠の窓) 押した状態を片付けて、次を待つ
constexpr Address JustPressed = 0x00722C24;     // (枠の制御) 枠を押した最初のフレーム
constexpr Address PressedIndex = 0x007229B0;    // (枠の制御) → 押した枠の番号
constexpr CodeCheck Checks[] = {{SetSlotSelected, 152, 0xCBE8CDCD}, {ClearDecision, 136, 0xD7B3260D}, {JustPressed, 32, 0x2D41DA05},
                                {PressedIndex, 32, 0x13F8A852}, {SlotNode, 44, 0xD804A58E}};
constexpr unsigned NodeEnabled = 217;  // 枠の部品: 押せるか。印を付けると、ゲームは押せなくする
constexpr unsigned GrabAllowed = 268;  // 枠の制御: 引いて掴めるか。ゲームの選ぶ画面は 0 にする
constexpr std::uint16_t EmptyItem = 0x7FFE;
bool ready = false;
Marks marks;
Screen *screen = nullptr;

void *Control(Screen *s) { return &s->drag_icon_control; }
void *Window(Screen *s) { return s->item_drag_window; }
std::uint8_t &Grab(Screen *s) { return static_cast<std::uint8_t *>(Control(s))[GrabAllowed]; }
bool Waiting(const Screen *s) { return s && s->state_calc_fn == BsMenuItem_WaitInput_Calc_addr && !s->state_calc_adj; }
std::uint16_t ItemAt(unsigned slot) {
    const auto at = reinterpret_cast<Address>(reinterpret_cast<AcnlPlayerInventoryFinanceF010 *(*)()>(Save_GetCurrentPlayer_addr)());
    if (slot >= Marks::Slots || !memory::IsHeapPointer(at)) return EmptyItem;
    return reinterpret_cast<const AcnlPlayerInventoryFinanceF010 *>(at)->pocket[slot].id & 0x7FFF;
}
// 印を付けた枠は押せなくなる。付け外しする時は、押せるように戻す。
void Show(unsigned slot, bool on) {
    reinterpret_cast<int (*)(void *, int, int)>(SetSlotSelected)(Window(screen), int(slot), on);
    if (on && marks.Now() == Mode::Many) static_cast<std::uint8_t *>(reinterpret_cast<void *(*)(void *, int)>(SlotNode)(Window(screen), int(slot)))[NodeEnabled] = 1;
}
void Drop() {
    marks.Begin(Mode::Off);
    screen = nullptr;
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
bool Ready() { return ready && !screen && Waiting(ActivePocketScreen()); }
bool Start(Mode mode) {
    if (mode == Mode::Off || !Ready()) return false;
    screen = ActivePocketScreen();
    marks.Begin(mode);
    reinterpret_cast<unsigned (*)(void *)>(ClearDecision)(Window(screen));
    Grab(screen) = 0;
    return true;
}
Mode Now() { return marks.Now(); }
std::uint16_t Mask() { return marks.Mask(); }
int Slot() { return marks.Now() == Mode::One ? marks.First() : -1; }
std::uint16_t Item() {
    const int slot = Slot();
    const auto item = slot < 0 ? EmptyItem : ItemAt(unsigned(slot));
    return item == EmptyItem ? 0 : item;
}
void Stop() {
    if (screen && ActivePocketScreen() == screen) {
        for (unsigned i = 0; i < Marks::Slots; ++i) if (marks.Has(i)) Show(i, false);
        Grab(screen) = 1;
    }
    Drop();
}
void Step() {
    if (!screen) return;
    auto *now = ActivePocketScreen();
    if (now != screen) { Drop(); return; }
    if (!Waiting(now)) Stop(); // 閉じる・タブを移る
}
bool Owns(const Screen *s) { return screen && s == screen && s == ActivePocketScreen(); }
int Wait(Screen *s) {
    void *control = Control(s);
    if (reinterpret_cast<int (*)(void *)>(JustPressed)(control)) {
        const int slot = reinterpret_cast<int (*)(void *)>(PressedIndex)(control);
        const auto before = marks.Mask();
        if (marks.Press(slot, slot < 0 || slot >= int(Marks::Slots) || ItemAt(unsigned(slot)) == EmptyItem)) {
            const auto changed = unsigned(before ^ marks.Mask());
            for (unsigned i = 0; i < Marks::Slots; ++i) if ((changed >> i & 1) && !marks.Has(i)) Show(i, false);
        }
    }
    if (reinterpret_cast<int (*)(const void *)>(ButtonActionControl_IsDecided_addr)(control)) {
        // 押した動きが終わると、枠は普段の見た目に戻る。その後で印を付け直す。
        reinterpret_cast<unsigned (*)(void *)>(ClearDecision)(Window(s));
        for (unsigned i = 0; i < Marks::Slots; ++i) if (marks.Has(i)) Show(i, true);
    }
    return 0;
}
void Forget(const Screen *s) { if (s == screen) Drop(); }
void Shutdown() {
    Stop();
    ready = false;
}
} // namespace gohan::game::pocket_select
