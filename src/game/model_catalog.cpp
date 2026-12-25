#include "game/model_catalog.hpp"
#ifdef GOHAN_DEV
#include "core/utf.hpp"
#include "game/bottom_screen.hpp"
#include "game/generated/api.hpp"
#include "game/heap.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/style_sound.hpp"
#include "game/vtable_override.hpp"
#include <algorithm>

namespace gohan::game::model_catalog {
namespace {
using namespace generated;
using Address = std::uintptr_t;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
template <class T> T &At(Address base, std::uint32_t offset) { return *reinterpret_cast<T *>(base + offset); }
template <class T> Address Addr(T *p) { return reinterpret_cast<Address>(p); }

constexpr Address OpenCatalog = 0x006D1BBC, SetButtonTexts = 0x00268DA4;
constexpr Address FreeMemory = 0x002FFA58;
constexpr Address OpenKind = 0x009497F0, Decided = 0x00949D48; // 開いた時の種類 / 決めた時の、一覧の「今の品」の値
constexpr Address ListMaker = 0x008489A8, WorksList = 0x007F3688; // 種類 1 の一覧を作る関数の欄と、元の関数（公共事業）
constexpr std::uint8_t WorksKind = 1, CatalogMenu = 124;
// 画面の中。
constexpr std::uint32_t PricePane = 2764, Buttons = 5268, ScreenList = 8156, ScreenLayout = 1328;
// 下のボタン 2 つ（もどる・けってい）: 並びの先頭の番地がある欄・1 つの大きさ・決めた時に鳴らす音の番号の欄。
constexpr std::uint32_t ButtonList = 264, ButtonBytes = 1304, ButtonSound = 204;
constexpr int TextBack = 77, TextDecide = 79; // もどる・けってい
// 一覧の仮想表の番号。
constexpr unsigned Slots = 26, DtorSlot = 0, DeleteSlot = 1, CurrentSlot = 8, NameSlot = 9, RefusedSlot = 10, PriceSlot = 11, BuildSlot = 13, WordSlot = 25;
constexpr CodeCheck Checks[] = {{OpenCatalog, 32, 0xB511CE2D}, {SetButtonTexts, 32, 0x2D79A8AC}, {WorksList, 32, 0x1485FE3A},
                                {0x0021A794, 32, 0x91C407BD}, {0x0021B26C, 32, 0xFBE8D309}, {0x0021A9FC, 32, 0xCBE9FF15}, {0x0021CF20, 32, 0x25A1C3A3},
                                {0x001ACF94, 32, 0x131B5227}, {FreeMemory, 32, 0x0140D1C7}, {0x001ACFA4, 32, 0x2B7DC5DC}, {InstSelect8_Ctor_addr, 32, 0xE5F88C80},
                                {InstSelect_SetSelectVisual_addr, 32, 0xD0B0F194}, {CommonScrollBar_SetPos_addr, 32, 0x2A487EAB}, {Heap_Alloc_addr, 32, 0x51AD3513}};
static_assert(sizeof(InstSelect8) == 4812);

struct Word { alignas(8) ScriptWordFix38 fixed{}; };
std::vector<std::string> rows;
std::vector<Word> words;
Word blank;
VtableOverride<Slots, 10> table;
InstSelect8 *list = nullptr;
bool wired = false, armed = false, usable = false, closing = false, close_sent = false, placed = false, finished = false;
int first_row = -1, seen_row = -1, result = -1;

int SelectedRow() { return list && list->selected_index >= 0 && std::size_t(list->selected_index) < words.size() ? list->selected_index : -1; }
// この一覧を持っているカタログの画面。
Address Screen() {
    for (auto *node = *reinterpret_cast<g_MenuScreenListHead_t *>(g_MenuScreenListHead_addr); node; node = node->next)
        if (const auto actor = Addr(node->actor); node->menu_id == CatalogMenu && memory::IsHeapPointer(actor) && list && At<const std::uint32_t>(actor, ScreenList) == Addr(list)) return actor;
    return 0;
}
// 値段の札は使わない。
void HidePrice(Address screen) {
    for (unsigned i = 0; i < 3; ++i) if (auto *pane = At<NwLytPane *>(screen, PricePane + 4 * i)) pane->flags &= ~1u;
    for (const char *name : {"P_tagL_sh_00", "P_tagL_00"})
        if (auto *pane = CALL(SsysMaLayoutNode_FindPane)(reinterpret_cast<SsysMaLayoutNode *>(screen + ScreenLayout), name)) pane->flags &= ~1u;
}

// 「けってい」の音を、HHD 式スタイル変更の「けってい」と同じにする。部品はこの画面の物なので、閉じれば無くなる。
void SetDecideSound(Address screen) {
    const auto buttons = At<const std::uint32_t>(screen, Buttons + ButtonList);
    if (!memory::Readable(buttons, ButtonBytes * 2)) return;
    At<std::uint32_t>(buttons, ButtonBytes + ButtonSound) = style_sound::SoundDecide;
}

// ---- 一覧の仮想関数 ----
int Current(InstSelect8 *) { return SelectedRow(); }
void *Name(InstSelect8 *) {
    // 画面は、行が変わるたびに、値段の表示を決めた後でここを呼ぶ。
    if (const auto screen = Screen()) HidePrice(screen);
    const int row = SelectedRow();
    return row < 0 ? &blank.fixed : &words[std::size_t(row)].fixed;
}
int Refused(InstSelect8 *) { return SelectedRow() < 0 || SelectedRow() != seen_row || !usable; }
int Price(InstSelect8 *) { return 0; }
int BuildRows(InstSelect8 *self) {
    self->item_count = int(words.size());
    if (const auto screen = Screen()) reinterpret_cast<int (*)(Address, int, int, const char *)>(SetButtonTexts)(screen + Buttons, TextBack, TextDecide, "SYS_2D_UI");
    return 1;
}
void *WordAt(InstSelect8 *, int row) { return row >= 0 && std::size_t(row) < words.size() ? &words[std::size_t(row)].fixed : &blank.fixed; }
int Destroy(InstSelect8 *self, unsigned slot) {
    // 画面は、決めた行を大域に書いてから一覧を捨てる。
    if (self == list) {
        const int row = *reinterpret_cast<const int *>(Decided);
        result = !closing && *reinterpret_cast<const std::uint8_t *>(g_MenuInputResult_addr) == 1 && row >= 0 && std::size_t(row) < rows.size() ? row : -1;
        table.Restore();
        list = nullptr;
        finished = true;
    }
    const auto *base = reinterpret_cast<const Address *>(InstSelect_8_vtable);
    self->vptr = const_cast<Address *>(base);
    return reinterpret_cast<int (*)(InstSelect8 *)>(base[slot])(self);
}
int Dtor(InstSelect8 *self) { return Destroy(self, DtorSlot); }
int Delete(InstSelect8 *self) { return Destroy(self, DeleteSlot); }

void *block = nullptr; // 要求の前に借りた、一覧の置き場。作る時に足りないと、画面は確かめずに落ちる
void *Make() {
    if (!armed || !block || *reinterpret_cast<const std::uint8_t *>(OpenKind) != WorksKind) return reinterpret_cast<void *(*)()>(WorksList)();
    armed = false;
    auto *made = CALL(InstSelect8_Ctor)(static_cast<InstSelect8 *>(block));
    block = nullptr;
    table.Install(reinterpret_cast<Address *>(&made->vptr), reinterpret_cast<const Address *>(InstSelect_8_vtable));
    table.Set(DtorSlot, Addr(Dtor)); table.Set(DeleteSlot, Addr(Delete));
    table.Set(CurrentSlot, Addr(Current)); table.Set(NameSlot, Addr(Name));
    table.Set(RefusedSlot, Addr(Refused)); table.Set(PriceSlot, Addr(Price));
    table.Set(BuildSlot, Addr(BuildRows)); table.Set(WordSlot, Addr(WordAt));
    table.Activate();
    made->text_capacity = 38;
    list = made;
    return made;
}
const PatchWord words_patch[] = {{ListMaker, std::uint32_t(Addr(Make)), 0x81E8BDD3}};
PatchSet patch(NativePatchMemory(), words_patch);
void GiveUp() {
    armed = false;
    if (block) reinterpret_cast<void (*)(void *)>(FreeMemory)(block);
    block = nullptr;
}

void SetWord(Word &word, const std::string &text) {
    CALL(script_WordFix38_Ctor)(&word.fixed);
    core::ToUtf16(text, reinterpret_cast<char16_t *>(word.fixed.text), 38);
}
} // namespace

Result Wire() {
    wired = VerifyNative(Checks) && patch.Wire() == Result::Ok;
    return wired ? Result::Ok : Result::Unsupported;
}
void Shutdown() {
    table.Restore();
    patch.Shutdown();
    wired = armed = false;
    list = nullptr;
}
bool Present() { return list != nullptr; }
bool SetRows(std::vector<std::string> next, int selected) {
    if (!wired || list || armed || next.empty() || next.size() > MaxRows) return false;
    rows = std::move(next);
    first_row = selected;
    return true;
}
bool Request() {
    if (!wired || list || armed || rows.empty() || !CALL(Menu_IsIdleAndEmpty)()) return false;
    if (*reinterpret_cast<const std::uint32_t *>(vc_MENU_FLAGS_addr) & MenuFlags_CloseRequested) return false; // 残っていると、出てすぐ閉じる
    auto *allocator = *reinterpret_cast<g_UiLayoutAllocator_t *>(g_UiLayoutAllocator_addr);
    if (!allocator || !allocator->heap || !heap::LayoutReserveLeft()) return false;
    // 行の文字は、一覧がある間は動かさない。
    words = std::vector<Word>(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) SetWord(words[i], rows[i]);
    SetWord(blank, "");
    if (patch.Set(true) != Result::Ok) return false;
    block = CALL(Heap_Alloc)(sizeof(InstSelect8), allocator->heap, 4);
    usable = closing = close_sent = placed = finished = false;
    seen_row = result = -1;
    armed = block != nullptr;
    if (armed && reinterpret_cast<int (*)(int)>(OpenCatalog)(WorksKind)) return true;
    GiveUp();
    patch.Set(false);
    return false;
}
bool Live() {
    // 上画面がメニューの 3D の場面になるのは、入り終わってから、「もどる」「けってい」のアニメが済むまで。
    return list && !list->animation_active && *reinterpret_cast<const std::uint8_t *>(g_RenderActiveScene_addr) == 1;
}
void Close() { if (list || armed) closing = true; }
void Step() {
    if (armed && CALL(Menu_IsIdleAndEmpty)()) { GiveUp(); finished = true; } // 受理されたのに作られなかった
    if (!armed && !list && patch.IsApplied()) patch.Set(false);
    if (close_sent && !list) { ClearBottomScreenClose(); close_sent = false; }
    if (!list) return;
    if (const int row = SelectedRow(); row != seen_row) { seen_row = row; usable = false; }
    if (!Live()) return;
    if (const auto screen = Screen()) SetDecideSound(screen);
    if (closing && !close_sent) { RequestBottomScreenClose(); close_sent = true; return; }
    if (!placed) {
        placed = true;
        if (first_row >= 0 && std::size_t(first_row) < words.size() && list->selected_index < 0) {
            CALL(CommonScrollBar_SetPos)(&list->scroll_bar, std::min(first_row, std::max(0, int(list->scroll_bar.max_top_row))));
            CALL(InstSelect_SetSelectVisual)(list, first_row, -1);
        }
    }
}
int Selected() { return seen_row; }
void Allow(bool value) { usable = value; }
bool TakeResult(int &row) {
    if (!finished) return false;
    finished = false;
    row = result;
    return true;
}
void Clear() {
    if (list || armed) return;
    std::vector<std::string>().swap(rows);
    std::vector<Word>().swap(words);
}
#undef CALL
} // namespace gohan::game::model_catalog
#endif
