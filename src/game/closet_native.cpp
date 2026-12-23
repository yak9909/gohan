#include "game/closet.hpp"
#include "game/bottom_screen.hpp"
#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/vtable_override.hpp"
#include <CTRPluginFramework.hpp>
#include <cstddef>
#include <cstring>

// タンス（収納の画面）は子の棚を持ち、棚の品の読み書きは棚の仮想関数が保存の収納へ直に行う。
// タンスの Ctor で印を見て、タンスの仮想表（破棄 2 つ・読み込み・毎フレーム）を写しに替え、読み込みで子の棚を
// 自分で作って棚の仮想表（枠の組み立て・品を読む・品を書く・空き枠）を写しに替える。
namespace gohan::game::closet {
namespace {
using namespace generated;
using Chest = AcnlBsMenuChestPrefixF006;
using Shelf = AcnlChangeStockItemPrefixF006;
using Player = AcnlPlayerInventoryFinanceF010;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
template <class T> T &At(void *object, unsigned offset) {
    return *reinterpret_cast<T *>(static_cast<std::uint8_t *>(object) + offset);
}
template <class T> T &Global(std::uintptr_t address) { return *reinterpret_cast<T *>(address); }
template <class T> std::uintptr_t Addr(T *p) { return reinterpret_cast<std::uintptr_t>(p); }

static_assert(offsetof(Chest, state_calc) == 52 && offsetof(Chest, state_adjust) == 56 && offsetof(Chest, cabinet) == 76 &&
              offsetof(Chest, item_drag_window) == 80 && offsetof(Chest, drag_control) == 33976 &&
              offsetof(Chest, input_locked) == 38700 && offsetof(Chest, build_step) == 38704);
static_assert(sizeof(Shelf) == 15528 && offsetof(Shelf, base_state_calc) == 12 && offsetof(Shelf, base_layout) == 624 &&
              offsetof(Shelf, out_anim) == 996 && offsetof(Shelf, state_calc) == 2636 && offsetof(Shelf, tab_groups) == 2664 &&
              offsetof(Shelf, current_tab) == 6236 && offsetof(Shelf, page_by_tab) == 6240 && offsetof(Shelf, page_count) == 6256 &&
              offsetof(Shelf, controls_index_base) == 6260 && offsetof(Shelf, chosen_control) == 6268 &&
              offsetof(Shelf, setup_done) == 15520 && offsetof(Shelf, item_index_base) == 15524);
static_assert(offsetof(ItemDragWindow, state_calc) == 12 && offsetof(ItemDragWindow, active_anim) == 1988 &&
              offsetof(ItemDragWindow, item_nodes) == 2192 && offsetof(ItemDragWindow, variant_nodes) == 17424 &&
              offsetof(ItemDragWindow, use_variant_nodes) == 33841);
static_assert(offsetof(AcnlDragControlPrefixF010, source) == 180 && offsetof(AcnlDragControlPrefixF010, state_calc) == 184 &&
              offsetof(AcnlDragControlPrefixF010, repeat_counter) == 216 && offsetof(AcnlDragControlPrefixF010, target) == 260);
static_assert(sizeof(ButtonActionNode) == 224 && offsetof(ButtonActionNode, anim_a) == 112 &&
              offsetof(ButtonActionNode, anim_b) == 152 && offsetof(ButtonActionNode, index) == 200);
static_assert(offsetof(UiAnim, transform) == 24 && offsetof(NwLytPane, flags) == 183);
static_assert(offsetof(Player, pocket) == 27600 && offsetof(Player, pocket_flags) == 27664);
static_assert(offsetof(AcnlMenuScreenNodeF006, next) == 8);

// 仮想表の欄（主の表の番号）。
constexpr unsigned ChestSlots = 25, ShelfSlots = 17;
constexpr unsigned ChestDtorSlot = 0, ChestDeleteSlot = 1, ChestLoadSlot = 3, ChestCalcSlot = 9;
constexpr unsigned ShelfSetupSlot = 9, ShelfGetSlot = 13, ShelfSetSlot = 14, ShelfEmptySlot = 16;
// 棚の 10 枠の後ろの前・次のボタン（UI の番号の基準からの相対）。
constexpr unsigned PreviousButton = 4, NextButton = 5;
constexpr unsigned PocketSlots = 16, ItemNodeBytes = 876, VariantNodeBytes = 916, NodeEnabled = 301;
constexpr unsigned Loaded = 3; // タンスの読み込みの段がこれ以上で表示中
// 掴んだ枠を元の位置へ戻す段。枠の「ずれ」を毎フレーム縮め、0 になったら終わる。
constexpr std::uintptr_t DragReturn = 0x002F5EE8;
constexpr unsigned NodeOffset = 268; // 枠の部品の中: ずれ（x・y・z）
constexpr std::uint32_t PageSound = 0x010003A5;
// 管理の +480 がタブ、+492 がチャットの窓。窓の +220 がキーボード、+52/+56 が毎フレームの関数と調整値。
// タブの +20 が状態機械、+6427 が選んでいるタブの番号。
constexpr unsigned MgrTab = 480, MgrChat = 492, ChatKeyboard = 220, ScreenNode = 20, ChatCalc = 52, ChatAdjust = 56;
constexpr unsigned TabMachine = 20, TabChosen = 6427;
constexpr std::int8_t ChatTab = 6;
constexpr int BackgroundToChat = 6;
// ページの数のタブは 1 つ。ほかのタブ・影は隠す（B_btn は当たり判定だけで、絵は親と別の兄弟にある）。
const char *const OneTab[4] = {"G_btnA_00", nullptr, nullptr, nullptr};
const char *const ExtraTabPanes[] = {"N_btn_01", "N_btn_02", "P_btn_sh_01", "P_btn_sh_02"};

bool wired = false, armed = false, close = false, gone = false, alloc_failed = false;
std::uint32_t room = 0;
Chest *actor = nullptr;
Shelf *shelf = nullptr;
unsigned native_depth = 0; // 自分の処理の中（持ち物を生で読む間）
std::vector<std::uint32_t> items;
unsigned initial_slot = 0;
std::uint32_t empty_word = EmptyItem;
VtableOverride<ChestSlots> chest_table;
VtableOverride<ShelfSlots> shelf_table;
struct NativeScope {
    NativeScope() { ++native_depth; }
    ~NativeScope() { --native_depth; }
};

unsigned Pages() { return PageCount(items.size()); }
long Index(Shelf *self, unsigned ui) { return SlotIndex(self->item_index_base, self->page_by_tab[0], ui, items.size()); }
Player *CurrentPlayer() {
    const auto address = Addr(reinterpret_cast<Player *(*)()>(Save_GetCurrentPlayer_addr)());
    return memory::IsHeapPointer(address) ? reinterpret_cast<Player *>(address) : nullptr;
}
void *Pocket() { auto *p = CurrentPlayer(); return p ? static_cast<void *>(p->pocket) : nullptr; }
UiAnim *Anim(std::uint8_t *storage) { return reinterpret_cast<UiAnim *>(storage); }
void Rebuild(Shelf *self) {
    // スクロールの段へ入らずに品と数字を作り直す。
    CALL(ChangeStockItem_RefreshItems)(self);
    CALL(ChangeListBase_UpdatePageCounters)(self);
}

// ---- 棚の仮想関数（写しの表から呼ばれる）----
void SetPages(Shelf *self) {
    self->current_tab = 0;
    self->page_count = Pages();
    for (auto &page : self->page_by_tab) page = initial_slot / SlotsPerPage + 1;
}
void HideExtraTabs(Shelf *self) {
    if (!self->setup_done) return;
    auto *layout = reinterpret_cast<SsysMaLayoutNode *>(self->base_layout);
    for (const char *name : ExtraTabPanes)
        if (auto *pane = CALL(SsysMaLayoutNode_FindPane)(layout, name)) pane->flags &= ~1u;
}
int SetupSlots(Shelf *self, unsigned base, void *binding) {
    SetPages(self);
    const int result = CALL(ChangeStockItem_SetupSlots)(self, base, binding);
    if (result) HideExtraTabs(self);
    return result;
}
ItemID *GetItem(Shelf *self, unsigned ui) {
    const long index = Index(self, ui);
    return reinterpret_cast<ItemID *>(index >= 0 && std::size_t(index) < items.size() ? &items[std::size_t(index)] : &empty_word);
}
void *SetItem(Shelf *, unsigned, const ItemID *) {
    // 複製元。ゲームが取り出し・交換・まとめの後に書いても、検索の結果は残す。
    return nullptr;
}
int FindEmpty(Shelf *self) {
    const unsigned base = self->item_index_base;
    for (unsigned i = 0; i < SlotsPerPage; ++i)
        if (GetItem(self, base + i)->id == EmptyItem) return int(base + i);
    return -1;
}

// ---- タンスの仮想関数 ----
void UpdatePocketInput(Chest *self) {
    // 埋まった枠への預け入れを防ぐゲームの「無効」を、取り出し専用の画面では外す。
    if (self->build_step < Loaded) return;
    auto &window = self->item_drag_window;
    for (unsigned i = 0; i < PocketSlots; ++i) {
        const std::uint8_t *node = window.use_variant_nodes ? window.variant_nodes + VariantNodeBytes * i
                                                            : window.item_nodes + ItemNodeBytes * i;
        if (!node[NodeEnabled]) CALL(ItemDragWindow_SetSlotDisabled)(&window, int(i), 0);
    }
}
int LoadStep(Chest *self, void *allocator) {
    NativeScope scope;
    if (close || Room() != room) {
        CALL(Actor_RequestDestroy)(self);
        return 3;
    }
    if (!self->cabinet) {
        auto *child = static_cast<Shelf *>(CALL(Heap_AllocDefault)(sizeof(Shelf)));
        if (!child) { alloc_failed = true; close = true; return 3; }
        CALL(ChangeStockItem_Ctor)(child);
        // 前の棚の表が残っていれば手放す（その棚はもう無い）。
        if (shelf_table.Active()) shelf_table.Forget();
        self->cabinet = child; // 失敗してもタンスの破棄で片付く
        if (!shelf_table.Install(reinterpret_cast<std::uintptr_t *>(child), reinterpret_cast<const std::uintptr_t *>(ChangeStockItem_vtable)) ||
            !shelf_table.Set(ShelfSetupSlot, Addr(SetupSlots)) || !shelf_table.Set(ShelfGetSlot, Addr(GetItem)) ||
            !shelf_table.Set(ShelfSetSlot, Addr(SetItem)) || !shelf_table.Set(ShelfEmptySlot, Addr(FindEmpty)) ||
            !shelf_table.Activate()) {
            // 元の表の棚は保存の収納を読み書きするので、表示させずに閉じる。
            shelf_table.Restore();
            alloc_failed = true; close = true;
            CALL(Actor_RequestDestroy)(self);
            return 3;
        }
        child->tab_groups = const_cast<const char **>(OneTab);
        shelf = child;
    }
    const int result = CALL(BsMenuChest_LoadStep)(self, allocator);
    UpdatePocketInput(self);
    return result;
}
bool In(const void *calc, std::uintptr_t function, int adjust) { return Addr(calc) == function && !adjust; }
// 検索の結果から取り出した後は、元の枠へ戻る動きを省く。落とし先が無い（途中でやめた）時は、普段どおり動かす。
void SnapBack(Chest *self) {
    auto &control = self->drag_control.base;
    if (!shelf || !control.source || !control.target || control.state_calc != DragReturn || control.state_adjust) return;
    const int from = CALL(DragIconControl_GetSourceIndex)(reinterpret_cast<AcnlDragEndpointsF008 *>(&self->drag_control));
    if (from < 0 || Index(shelf, unsigned(from)) < 0) return;
    for (unsigned axis = 0; axis < 3; ++axis) At<float>(control.source, NodeOffset + 4 * axis) = 0;
    reinterpret_cast<int (*)(void *)>(DragReturn)(&control); // このフレームのうちに位置を直し、後片付けまで済ませる
}
int Calc(Chest *self) {
    NativeScope scope;
    auto &control = self->drag_control.base;
    auto *node = reinterpret_cast<ButtonActionNode *>(control.source);
    if (shelf && node && !control.target) {
        const unsigned index = unsigned(node->index), base = shelf->controls_index_base;
        if (index >= base && (index - base == PreviousButton || index - base == NextButton)) {
            // ページのボタン: リピートの待ちと、決定のアニメの待ちを省く。
            control.repeat_counter = -1;
            control.repeat_threshold = 1;
            if (control.state_calc == ButtonActionControl_StateDecideAnim_addr && !control.state_adjust)
                for (auto *storage : {node->anim_a, node->anim_b})
                    if (Anim(storage)->transform) CALL(UiAnim_SetFrameToEnd)(Anim(storage));
        }
    }
    UpdatePocketInput(self);
    const int result = CALL(BsMenuChest_Calc)(self);
    SnapBack(self);
    // 棚が待機に戻った段では、ページ・タブ待ちをもう 1 度進める（決定のアニメを省いた分）。
    if (shelf && In(self->state_calc, BsMenuChest_WaitPageOrTab_addr, self->state_adjust) &&
        In(shelf->state_calc, ChangeListBase_WaitInput_addr, shelf->state_adjust))
        CALL(BsMenuChest_WaitPageOrTab)(self);
    if (shelf && In(self->state_calc, BsMenuChest_WaitLeave_addr, self->state_adjust)) {
        // 閉じる段: 棚と持ち物の窓の退場のアニメを終端へ進め、ゲームの片付けと破棄の要求はそのまま通す。
        if (In(shelf->base_state_calc, ChangeRentalBase_ExitUpdate_addr, shelf->base_state_adjust)) {
            CALL(UiAnim_SetFrameToEnd)(Anim(shelf->out_anim));
            CALL(ChangeRentalBase_ExitUpdate)(shelf);
        }
        auto &window = self->item_drag_window;
        if (In(window.state_calc, ItemDragWindow_ExitUpdate_addr, window.state_adjust) && window.active_anim) {
            CALL(UiAnim_SetFrameToEnd)(window.active_anim);
            CALL(ItemDragWindow_ExitUpdate)(&window);
        }
        CALL(BsMenuChest_WaitLeave)(self);
    }
    UpdatePocketInput(self);
    if (shelf) HideExtraTabs(shelf);
    return result;
}
int DestroyChest(Chest *self, unsigned slot) {
    // 元の表へ戻してから元の破棄を呼ぶ（破棄の中で仮想関数が呼ばれても元の物）。棚はタンスが破棄する。
    const auto original = reinterpret_cast<int (*)(Chest *)>(reinterpret_cast<const std::uintptr_t *>(BsMenuChest_vtable)[slot]);
    const bool own = self == actor;
    if (own) {
        chest_table.Restore();
        shelf_table.Forget();
        actor = nullptr; shelf = nullptr; gone = true;
    } else {
        *reinterpret_cast<std::uintptr_t *>(self) = BsMenuChest_vtable;
    }
    return original(self);
}
int ChestDtor(Chest *self) { return DestroyChest(self, ChestDtorSlot); }
int ChestDelete(Chest *self) { return DestroyChest(self, ChestDeleteSlot); }

// ---- フック ----
__attribute__((noinline)) Chest *Construct(Chest *self) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    Chest *const result = hook.OriginalFunction<Chest *>(self);
    // 作っている画面の登録 ID が、収納の画面（メニュー 61）の物の時だけ。
    const auto registry = Global<g_MenuScreenIdTable_t>(g_MenuScreenIdTable_addr)[ChestMenu];
    if (armed && !actor && Global<g_OpeningScreenId_t>(g_OpeningScreenId_addr) == registry &&
        chest_table.Install(reinterpret_cast<std::uintptr_t *>(self), reinterpret_cast<const std::uintptr_t *>(BsMenuChest_vtable))) {
        chest_table.Set(ChestDtorSlot, Addr(ChestDtor));
        chest_table.Set(ChestDeleteSlot, Addr(ChestDelete));
        chest_table.Set(ChestLoadSlot, Addr(LoadStep));
        chest_table.Set(ChestCalcSlot, Addr(Calc));
        if (chest_table.Activate()) actor = self;
        else chest_table.Restore();
    }
    return result;
}
__attribute__((noinline)) ItemID *ReadPocket(void *container, unsigned slot, std::uint8_t *flag, unsigned fallback) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    // 自分の画面の処理の間だけ、持ち物は生の 4 B と旗を返す（低い ID・ボツが空に見えるのを避ける）。
    if (native_depth && slot < PocketSlots && container && container == Pocket()) {
        auto *player = CurrentPlayer();
        if (flag) *flag = player->pocket_flags[slot];
        return &player->pocket[slot];
    }
    return hook.OriginalFunction<ItemID *>(container, slot, flag, fallback);
}
__attribute__((noinline)) int WriteItem(Chest *self, unsigned ui, const ItemID *item) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (!actor || self != actor) return hook.OriginalFunction<int>(self, ui, item);
    NativeScope scope;
    if (ui < PocketSlots && item) {
        auto *player = CurrentPlayer();
        if (!player) return 0;
        auto *endpoints = reinterpret_cast<AcnlDragEndpointsF008 *>(&self->drag_control);
        const int from = CALL(DragIconControl_GetSourceIndex)(endpoints);
        const int to = CALL(DragIconControl_GetTargetIndex)(endpoints);
        std::uint32_t word;
        std::memcpy(&word, item, 4);
        // 持ち物を棚へ送る操作は捨てる（交換の相手の品を持ち物へ戻さない）。
        if (from == int(ui) && shelf && to >= 0 && Index(shelf, unsigned(to)) >= 0) word = EmptyItem;
        // ゲームの書き込みは低い ID・ボツを空や別の ID に直すので、4 B をそのまま書く。
        std::memcpy(&player->pocket[ui], &word, 4);
        player->pocket_flags[ui] = 0;
        return reinterpret_cast<int (*)(void *, unsigned)>(vc_LOADICON_addr)(&self->item_drag_window, ui);
    }
    return hook.OriginalFunction<int>(self, ui, item);
}
__attribute__((noinline)) int PageStep(Shelf *self, unsigned ui, std::uint32_t r2) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    // 先頭の LDR の後に入るので、r2 はその値のまま元へ渡す。
    if (!shelf || self != shelf) return hook.OriginalFunction<int>(self, ui, r2);
    const unsigned base = self->controls_index_base;
    if (ui < base || (ui - base != PreviousButton && ui - base != NextButton)) return 0;
    const unsigned relative = ui - base;
    self->chosen_control = relative;
    self->page_by_tab[0] = StepPage(self->page_by_tab[0], Pages(), relative == PreviousButton);
    // スクロールの段へ入らずに作り直す。タンスの待ちは棚の待機の判定ですぐ終わる。
    Rebuild(self);
    return 1;
}

const HookSpec hooks[] = {
    {{ClosetCtor_addr, ClosetCtor_len, ClosetCtor_crc32}, Addr(Construct), HookKind::Mitm},
    {{ClosetPocketRead_addr, ClosetPocketRead_len, ClosetPocketRead_crc32}, Addr(ReadPocket), HookKind::Mitm},
    {{ClosetWriteItem_addr, ClosetWriteItem_len, ClosetWriteItem_crc32}, Addr(WriteItem), HookKind::Mitm},
    {{ClosetPageStep_addr, ClosetPageStep_len, ClosetPageStep_crc32}, Addr(PageStep), HookKind::Mitm},
};
HookBatch batch(NativeHookBackend(), hooks);
// 仮想表の差し替える欄が、名前の付いた元の関数を指しているか。
CodeCheck SlotCheck(std::uintptr_t table, unsigned slot, std::uintptr_t function) {
    return {table + slot * 4, 4, WordCrc32(std::uint32_t(function))};
}
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    const CodeCheck checks[] = {
        {ClosetPageEntry_addr, ClosetPageEntry_len, ClosetPageEntry_crc32},
        {ClosetCall0_addr, ClosetCall0_len, ClosetCall0_crc32}, {ClosetCall1_addr, ClosetCall1_len, ClosetCall1_crc32},
        {ClosetCall2_addr, ClosetCall2_len, ClosetCall2_crc32}, {ClosetCall3_addr, ClosetCall3_len, ClosetCall3_crc32},
        {ClosetCall4_addr, ClosetCall4_len, ClosetCall4_crc32}, {ClosetCall5_addr, ClosetCall5_len, ClosetCall5_crc32},
        {ClosetCall6_addr, ClosetCall6_len, ClosetCall6_crc32}, {ClosetCall7_addr, ClosetCall7_len, ClosetCall7_crc32},
        {ClosetCall8_addr, ClosetCall8_len, ClosetCall8_crc32}, {ClosetCall9_addr, ClosetCall9_len, ClosetCall9_crc32},
        {ClosetCall10_addr, ClosetCall10_len, ClosetCall10_crc32}, {ClosetCall11_addr, ClosetCall11_len, ClosetCall11_crc32},
        {ClosetCall12_addr, ClosetCall12_len, ClosetCall12_crc32}, {ClosetCall13_addr, ClosetCall13_len, ClosetCall13_crc32},
        {ClosetCall14_addr, ClosetCall14_len, ClosetCall14_crc32}, {ClosetCall15_addr, ClosetCall15_len, ClosetCall15_crc32},
        {ClosetCall16_addr, ClosetCall16_len, ClosetCall16_crc32}, {ClosetCall17_addr, ClosetCall17_len, ClosetCall17_crc32},
        {ClosetCall18_addr, ClosetCall18_len, ClosetCall18_crc32}, {ClosetCall19_addr, ClosetCall19_len, ClosetCall19_crc32},
        {ClosetCall20_addr, ClosetCall20_len, ClosetCall20_crc32},
        {DragReturn, 8, 0x6E2DC3D9}, {0x0029B65C, 32, 0x16D099BB},
        SlotCheck(BsMenuChest_vtable, ChestDtorSlot, BsMenuChest_Dtor_addr),
        SlotCheck(BsMenuChest_vtable, ChestDeleteSlot, BsMenuChest_DeletingDtor_addr),
        SlotCheck(BsMenuChest_vtable, ChestLoadSlot, BsMenuChest_LoadStep_addr),
        SlotCheck(BsMenuChest_vtable, ChestCalcSlot, BsMenuChest_Calc_addr),
        SlotCheck(ChangeStockItem_vtable, ShelfSetupSlot, ChangeStockItem_SetupSlots_addr),
        SlotCheck(ChangeStockItem_vtable, ShelfGetSlot, ChangeStockItem_GetItem_addr),
        SlotCheck(ChangeStockItem_vtable, ShelfSetSlot, ChangeStockItem_SetItem_addr),
        SlotCheck(ChangeStockItem_vtable, ShelfEmptySlot, ChangeStockItem_FindEmptyUiIndex_addr),
    };
    if (!VerifyNative(checks)) return Result::Unsupported;
    const auto result = batch.Wire();
    wired = result == Result::Ok;
    return result;
}
void Shutdown() {
    // 画面が残っていれば元の表へ戻してからフックを外す（ゲームを止めた間に呼ばれる）。
    // 元の表の棚は保存の収納を読むので、ページは収納の範囲（1 ページ目）へ戻す。
    if (shelf) {
        for (auto &page : shelf->page_by_tab) page = 1;
        shelf->page_count = 1;
    }
    shelf_table.Restore();
    chest_table.Restore();
    batch.Shutdown();
    actor = nullptr; shelf = nullptr;
    armed = close = gone = alloc_failed = false;
    std::vector<std::uint32_t>().swap(items);
    wired = false;
}
bool Wired() { return wired; }

void Arm(std::uint32_t r) { armed = true; room = r; close = gone = alloc_failed = false; }
void Disarm() { armed = false; }
void RequestClose() { close = true; }
bool CloseRequested() { return close; }
bool Present() { return actor != nullptr; }
bool TakeGone() { const bool g = gone; gone = false; return g; }
unsigned BuildStep() { return actor ? actor->build_step : 0; }
bool TakeAllocFailed() { const bool f = alloc_failed; alloc_failed = false; return f; }
void SetItems(std::vector<std::uint32_t> &&next, unsigned initial) {
    items.swap(next);
    std::vector<std::uint32_t>().swap(next);
    initial_slot = initial;
    if (!shelf) return;
    SetPages(shelf);
    if (shelf->setup_done) Rebuild(shelf);
}
void ClearItems() { std::vector<std::uint32_t>().swap(items); initial_slot = 0; }
void ShiftPages(unsigned before, unsigned after) {
    if (!shelf || !actor || (!before && !after) || actor->input_locked || actor->drag_control.base.target ||
        !In(actor->state_calc, BsMenuChest_WaitInput_addr, actor->state_adjust)) return;
    const unsigned count = Pages(), page = shelf->page_by_tab[0];
    const unsigned next = closet::ShiftPages(page, count, before, after);
    if (next == page) return;
    shelf->page_by_tab[0] = next;
    Rebuild(shelf);
    sound::Play(PageSound);
}
void SignalClose() {
    if (actor && close && actor->build_step >= Loaded) Global<std::uint32_t>(vc_MENU_FLAGS_addr) |= MenuFlags_CloseRequested;
}
void ClearMenuFlags() {
    Global<std::uint32_t>(vc_MENU_FLAGS_addr) &= ~std::uint32_t(MenuFlags_EnterStarted | MenuFlags_CloseRequested);
}

std::uint32_t Room() { return std::uint32_t(CALL(Room_GetCurrentId)()); }
void *Manager() {
    void *mgr = Global<g_BsMenuMgr_t>(g_BsMenuMgr_addr);
    return memory::IsHeapPointer(Addr(mgr)) ? mgr : nullptr;
}
bool PlayerReady() { return CurrentPlayer() != nullptr; }
bool RequestOpen() { return CALL(Menu_RequestOpen)(int(ChestMenu), 0) != 0; }
std::uint8_t MenuOpenState() { return Global<g_MenuOpenState_t>(g_MenuOpenState_addr); }
bool OnlyChat(void *mgr) {
    if (!mgr) return false;
    auto *chat = At<std::uint8_t *>(mgr, MgrChat);
    if (!memory::IsHeapPointer(Addr(chat))) return false;
    auto *keyboard = At<std::uint8_t *>(chat, ChatKeyboard);
    unsigned count = 0;
    for (auto *node = Global<g_MenuScreenListHead_t>(g_MenuScreenListHead_addr); node; node = node->next) {
        const auto *p = reinterpret_cast<std::uint8_t *>(node);
        if (++count > 2 || (p != chat + ScreenNode && (!keyboard || p != keyboard + ScreenNode))) return false;
    }
    return true;
}
bool ChatGone(void *mgr) {
    return mgr && !At<void *>(mgr, MgrChat) && !Global<g_BsSkb_t>(g_BsSkb_addr) && CALL(Menu_IsIdleAndEmpty)();
}
bool ReopenChat(void *mgr) {
    if (!mgr || !CALL(Menu_IsIdleAndEmpty)()) return false;
    const auto snapshot = ReadBottomScreen();
    if (!snapshot.available || !snapshot.tab_settled || !snapshot.commands_consumed) return false;
    auto *tab = At<std::uint8_t *>(mgr, MgrTab);
    if (!memory::IsHeapPointer(Addr(tab))) return false;
    // 下画面を隠したまま普通のチャットを要求する（タブ 6 の普通の経路の地図の戻り・タブの入場を省く）。
    if (!CALL(Menu_RequestOpen)(int(ChatMenu), 1)) return false;
    At<std::int8_t>(tab, TabChosen) = ChatTab;
    CALL(BsMenuBg_StartLeave)(Global<g_BsMenuBg_t>(g_BsMenuBg_addr), BackgroundToChat);
    return true;
}
bool ChatWaiting(void *mgr) {
    if (!mgr) return false;
    auto *chat = At<std::uint8_t *>(mgr, MgrChat);
    return memory::IsHeapPointer(Addr(chat)) && At<std::uint32_t>(chat, ChatCalc) == ChatWindow_ConsumeInputResult_addr &&
           !At<std::uint32_t>(chat, ChatAdjust);
}
void WaitChatEnd(void *mgr) {
    auto *tab = mgr ? At<std::uint8_t *>(mgr, MgrTab) : nullptr;
    if (!memory::IsHeapPointer(Addr(tab))) return;
    CALL(BsMenuTab_ChangeState)(tab + TabMachine, BsMenuTab_WaitChatEndUpdate_addr, 0);
}
#undef CALL
} // namespace gohan::game::closet
