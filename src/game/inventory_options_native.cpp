#include "game/inventory_options.hpp"
#include "game/encrypted_value.hpp"
#include "game/field_items.hpp"
#include "game/game_sound.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/pocket_screen.hpp"
#include "game/script_word_res.hpp"
#include <CTRPluginFramework.hpp>
#include <cstring>

// ゲームの選択窓は「行の数と取消の行を決める → 行の記述子を 1 つずつ写す → まとめて確定する」の順に組まれる。
// その 3 つと、組み立ての入口・決定の振り分けにフックを入れて、取消の行の手前へ自前の行を差し込む。
namespace gohan::game::inventory_options {
namespace {
using namespace generated;
using System = AcnlItemSelectSystemPrefixF010;
using Row = AcnlItemSelectRowF010;
using Descriptor = AcnlItemOptionDescriptorF010;
using Player = AcnlPlayerInventoryFinanceF010;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(sizeof(Row) == 172 && offsetof(Row, word) == 8 && offsetof(Row, action_id) == 168);
static_assert(sizeof(Descriptor) == 32 && offsetof(Descriptor, action_id) == 24 && offsetof(Descriptor, sound_kind) == 28);
static_assert(offsetof(System, rows) == 12 && offsetof(System, capacity) == 16);
static_assert(offsetof(BsMenuItem, state_vtbl) == 164 && offsetof(BsMenuItem, selected_slot) == 204 &&
              offsetof(BsMenuItem, choice_item) == 224 && offsetof(BsMenuItem, choice_item.select_window) == 444 &&
              offsetof(BsMenuItem, item_drag_window) == 7872);
static_assert(offsetof(Player, pocket) == 27600 && offsetof(Player, pocket_flags) == 27664 &&
              offsetof(Player, storage) == 0x92F0 && offsetof(Player, loan) == 0x6B94 && offsetof(Player, bank) == 0x6B8C);

constexpr std::uint32_t ActionBase = 0x40; // 自前の行の動作の番号（0x40 + 種類）。ゲームの番号と重ならない
constexpr std::uint8_t RowSoundKind = 7;   // 行の区分（旧版と同じ）
constexpr unsigned BellBagCategory = 2;
constexpr std::uint32_t SoundDuplicate = 0x01000406, SoundStore = 0x0100038E, SoundRepay = 0x01000492;
constexpr std::size_t KeepHandRows = 1254; // 窓の中: 決めた後に手のカーソルを戻さない行（行の番号のビット）
const char16_t *const RowText[KindCount] = {u"複製", u"ラッピング", u"収納する", u"ローンを返す", u"指定", u"じめんにうめる", u"みせびらかす"};
constexpr std::size_t HoleCell = 7856; // 持ち物の画面の中: 「うめる」が使う穴のマス（縦横 2 つの整数）
constexpr std::uintptr_t FindHole = 0x00598EC4, CanBury = 0x0076BC3C, IsPattern = 0x00767930;

NoticeSink notice = nullptr;
PickSink pick = nullptr;
unsigned mask = 0;
bool wired = false;
// 組み立ての間だけ立つ印（入れ子で呼ばれても戻せるよう、前の値を控えて戻す）。
BsMenuItem *building = nullptr;
// 最後に足した窓の控え。決定の時、画面・枠・品が今も同じ時だけ処理する。
BsMenuItem *shownScreen = nullptr;
unsigned shownSlot = 0, originalCount = 0, keptCount = 0, extraCount = 0; // 元の行の数・そのうち残す数（どちらも取消を含む）・足す数
std::uint32_t shownItem = 0;
Kind extraKinds[KindCount];
alignas(8) Descriptor cancel{};
bool cancelCopied = false, committing = false;

Player *CurrentPlayer() {
    const auto address = reinterpret_cast<std::uintptr_t>(reinterpret_cast<Player *(*)()>(Save_GetCurrentPlayer_addr)());
    return memory::IsHeapPointer(address) ? reinterpret_cast<Player *>(address) : nullptr;
}
std::uint32_t Word(const ItemID &item) { std::uint32_t w; std::memcpy(&w, &item, 4); return w; }
void SetWord(ItemID &item, std::uint32_t w) { std::memcpy(&item, &w, 4); }
bool Owned(BsMenuItem *screen) { return screen && screen == ActivePocketScreen(); }
void WritePocket(BsMenuItem *screen, Player &player, unsigned slot, std::uint32_t item, std::uint8_t flag = 0) {
    SetWord(player.pocket[slot], item);
    player.pocket_flags[slot] = flag;
    reinterpret_cast<int (*)(void *, unsigned)>(vc_LOADICON_addr)(screen->item_drag_window, slot);
}
void Tell(Notice n) { if (notice) notice(n); }
unsigned Category(const ItemID &item) { return CALL(Item_GetParamCategory)(&item); }

// ゲームが「うめる」「みせびらかす」の行を出すかと同じ見方で、足してよい行を絞る。穴のマスは、ゲームの動作が読む所へ入る。
unsigned OfferedNow(BsMenuItem *screen, Player &player, unsigned slot) {
    if (!(mask & (BitOf(Bury) | BitOf(ShowOff)))) return mask;
    const ItemID &item = player.pocket[slot];
    Scene scene{};
    scene.plain = player.pocket_flags[slot] == 0;
    scene.outdoor = CALL(Room_HasFlags)(4, CALL(Room_GetCurrentId)()) != 0;
    scene.model = field_items::HasModel(std::uint16_t(Word(item)));
    scene.category = Category(item);
    scene.buriable = reinterpret_cast<int (*)(const ItemID *)>(CanBury)(&item) || reinterpret_cast<int (*)(const ItemID *)>(IsPattern)(&item);
    if ((mask & BitOf(Bury)) && scene.plain && scene.outdoor && !scene.buriable) {
        auto *cell = reinterpret_cast<std::int32_t *>(reinterpret_cast<std::uint8_t *>(screen) + HoleCell);
        scene.hole = reinterpret_cast<int (*)(std::int32_t *, std::int32_t *)>(FindHole)(cell, cell + 1) != 0;
    }
    return Offered(mask, scene);
}
void RunKind(BsMenuItem *screen, Kind kind) {
    auto *player = CurrentPlayer();
    const unsigned slot = static_cast<unsigned>(screen->selected_slot);
    if (!player || slot >= 16 || screen != shownScreen || slot != shownSlot || Word(player->pocket[slot]) != shownItem)
        return;
    const std::uint32_t item = shownItem;
    if (IsEmptyItem(item)) return;
    switch (kind) {
    case Duplicate: {
        // ボツアイテムを空きとみなすゲームの探し方は使わず、生の空き枠にだけ写す。
        std::uint32_t words[16];
        for (unsigned i = 0; i < 16; ++i) words[i] = Word(player->pocket[i]);
        const int to = FindRawEmpty(words, 16);
        if (to < 0) { Tell(Notice::PocketFull); return; }
        WritePocket(screen, *player, unsigned(to), item, player->pocket_flags[slot]);
        sound::Play(SoundDuplicate);
        return;
    }
    case Wrap:
        WritePocket(screen, *player, slot, item, 1);
        sound::Play(SoundDuplicate);
        return;
    case Store: {
        std::uint32_t words[180];
        for (unsigned i = 0; i < 180; ++i) words[i] = Word(player->storage[i]);
        const int to = FindRawEmpty(words, 180);
        if (to < 0) { Tell(Notice::StorageFull); return; }
        SetWord(player->storage[to], item);
        WritePocket(screen, *player, slot, EmptyId);
        sound::Play(SoundStore);
        return;
    }
    case RepayLoan: {
        alignas(8) ItemID bag; SetWord(bag, item);
        if (Category(bag) != BellBagCategory || !EncryptedValue::ChecksumValid(player->loan) ||
            !EncryptedValue::ChecksumValid(player->bank)) return;
        const auto money = CALL(Item_GetSellPrice)(&bag);
        const auto debt = static_cast<std::int32_t>(CALL(Save_DecryptValue)(&player->loan));
        const auto bank = static_cast<std::int32_t>(CALL(Save_DecryptValue)(&player->bank));
        const auto r = RepayWithBag(money, debt, bank);
        if (r.result == RepayResult::BankFull) { Tell(Notice::BankFull); return; }
        if (r.result != RepayResult::Done) return;
        CALL(Save_EncryptValue)(&player->loan, static_cast<std::uint32_t>(r.debt));
        if (r.bank != bank) CALL(Save_EncryptValue)(&player->bank, static_cast<std::uint32_t>(r.bank));
        WritePocket(screen, *player, slot, EmptyId);
        sound::Play(SoundRepay);
        return;
    }
    case Pick:
        if (pick) pick(item & 0xFFFF7FFFu);
        sound::Play(sound::Decide);
        return;
    default: return;
    }
}

__attribute__((noinline)) int Build(BsMenuItem *screen, unsigned slot) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    BsMenuItem *const saved = building;
    building = (mask & OwnBits) && slot < 16 && Owned(screen) ? screen : nullptr;
    extraCount = 0;
    cancelCopied = false;
    const int result = hook.OriginalFunction<int>(screen, slot);
    building = saved;
    return result;
}
__attribute__((noinline)) int SetCount(System *system, int count, int cancelIndex) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    // 呼んだのがこの画面の選択の仕組みで、行が 1〜6、取消が最後の行の時だけ。
    if (building && !committing && system == &building->choice_item.base && count >= 1 && count <= int(MaxRows) &&
        cancelIndex == count - 1) {
        auto *player = CurrentPlayer();
        const unsigned slot = static_cast<unsigned>(building->selected_slot);
        if (player && slot < 16) {
            originalCount = unsigned(count);
            shownScreen = building;
            shownSlot = slot;
            shownItem = Word(player->pocket[slot]);
            if (!IsEmptyItem(shownItem)) {
                const auto plan = PlanRows(originalCount, system->capacity, OfferedNow(building, *player, slot),
                                           Category(player->pocket[slot]) == BellBagCategory, extraKinds);
                keptCount = plan.kept;
                extraCount = plan.extra;
                count = int(keptCount + extraCount);
                cancelIndex = count - 1;
            }
        }
    }
    return hook.OriginalFunction<int>(system, count, cancelIndex);
}
__attribute__((noinline)) int CopyRow(System *system, int index, const Descriptor *descriptor) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    // 元の取消の行を控える（自前の行の後ろへ動かすため）。
    if (building && !committing && system == &building->choice_item.base && extraCount &&
        index == int(originalCount) - 1 && descriptor) {
        std::memcpy(&cancel, descriptor, sizeof(cancel));
        cancelCopied = true;
    }
    return hook.OriginalFunction<int>(system, index, descriptor);
}
__attribute__((noinline)) int Commit(System *system) {
    // 中で CopyRow のフックを呼ぶと今のフックの文脈が替わるので、元の関数の文脈は先に取る。
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (building && system == &building->choice_item.base && extraCount && cancelCopied) {
        committing = true;
        // 外した元の行の所には、自前の行か取消を上書きする。その行に付いていた印も消す。
        auto *keep = reinterpret_cast<std::uint16_t *>(reinterpret_cast<std::uint8_t *>(&building->choice_item.select_window) + KeepHandRows);
        *keep = std::uint16_t(*keep & ((1u << (keptCount - 1)) - 1));
        for (unsigned i = 0; i < extraCount; ++i) {
            const unsigned index = keptCount - 1 + i;
            alignas(8) Descriptor row{};
            const Kind kind = extraKinds[i];
            row.action_id = kind == Bury ? GameBury : kind == ShowOff ? GameShowOff : ActionBase + kind;
            if (kind == ShowOff) *keep = std::uint16_t(*keep | (1u << index)); // ゲームの「みせびらかす」の行と同じ印
            row.sound_kind = RowSoundKind;
            CALL(ItemSelectSystem_SetOptionDescriptor)(system, int(index), &row);
            void *word = system->rows[index].word;
            const script::WordRes text(RowText[extraKinds[i]]);
            const auto set = (*reinterpret_cast<void (***)(void *, const void *)>(word))[6];
            set(word, &text);
        }
        CALL(ItemSelectSystem_SetOptionDescriptor)(system, int(keptCount - 1 + extraCount), &cancel);
        committing = false;
    }
    return hook.OriginalFunction<int>(system);
}
__attribute__((noinline)) unsigned Decide(BsMenuItem *screen) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (Owned(screen) && screen == shownScreen &&
        reinterpret_cast<int (*)(void *)>(ItemSelectWindow_IsIdle_addr)(&screen->choice_item.select_window)) {
        Row *selected = CALL(ItemSelectSystem_GetSelectedRow)(&screen->choice_item.base);
        const std::uint32_t action = selected ? selected->action_id : 0;
        if (action >= ActionBase && action < ActionBase + KindCount) {
            CALL(ItemSelectSystem_ClearSelection)(&screen->choice_item.base);
            const auto kind = static_cast<Kind>(action - ActionBase);
            if (mask & BitOf(kind)) RunKind(screen, kind);
            // 旧版と同じく、切り替えの関数が r0 に残した値をそのまま返す。
            return reinterpret_cast<unsigned (*)(void *, unsigned, int)>(BsMenuItem_ChangeState_addr)(
                &screen->state_vtbl, BsMenuItem_WaitInput_Calc_addr, 0);
        }
    }
    return hook.OriginalFunction<unsigned>(screen);
}

const HookSpec hooks[] = {
    {{InventoryBuild_addr, InventoryBuild_len, InventoryBuild_crc32}, reinterpret_cast<std::uintptr_t>(Build), HookKind::Mitm},
    {{InventoryRowCount_addr, InventoryRowCount_len, InventoryRowCount_crc32}, reinterpret_cast<std::uintptr_t>(SetCount), HookKind::Mitm},
    {{InventoryRowCopy_addr, InventoryRowCopy_len, InventoryRowCopy_crc32}, reinterpret_cast<std::uintptr_t>(CopyRow), HookKind::Mitm},
    {{InventoryRowCommit_addr, InventoryRowCommit_len, InventoryRowCommit_crc32}, reinterpret_cast<std::uintptr_t>(Commit), HookKind::Mitm},
    {{InventoryDecide_addr, InventoryDecide_len, InventoryDecide_crc32}, reinterpret_cast<std::uintptr_t>(Decide), HookKind::Mitm},
};
const CodeCheck checks[] = {
    {FindHole, 32, 0x402C1F3Fu}, {CanBury, 32, 0x52C1FDFDu}, {IsPattern, 32, 0x2562BFF0u},
    {InventoryIdle_addr, InventoryIdle_len, InventoryIdle_crc32},
    {InventorySelectedRow_addr, InventorySelectedRow_len, InventorySelectedRow_crc32},
    {InventoryClearSelection_addr, InventoryClearSelection_len, InventoryClearSelection_crc32},
    {InventoryChangeState_addr, InventoryChangeState_len, InventoryChangeState_crc32},
    {InventoryWaitInput_addr, InventoryWaitInput_len, InventoryWaitInput_crc32},
    {InventoryCategory_addr, InventoryCategory_len, InventoryCategory_crc32},
    {InventorySellPrice_addr, InventorySellPrice_len, InventorySellPrice_crc32},
    {InventoryLoadIcon_addr, InventoryLoadIcon_len, InventoryLoadIcon_crc32},
};
constexpr std::uint32_t Nop = 0xE1A00000u;
const PatchWord eatWord[] = {{InventoryEat_addr, Nop, InventoryEat_crc32}};
const PatchWord dropWord[] = {{InventoryDrop_addr, Nop, InventoryDrop_crc32}};
HookBatch batch(NativeHookBackend(), hooks);
PatchSet eat(NativePatchMemory(), eatWord), drop(NativePatchMemory(), dropWord);
struct NativeOption { unsigned bit; PatchSet &patch; };
NativeOption native[] = {{EatBit, eat}, {DropBit, drop}};
} // namespace

Result Wire(NoticeSink sink, PickSink picked) {
    if (wired) return Result::Ok;
    if (!VerifyNative(checks)) return Result::Unsupported;
    if (eat.Wire() != Result::Ok || drop.Wire() != Result::Ok) {
        eat.Shutdown(); drop.Shutdown();
        return Result::Unsupported;
    }
    const auto result = batch.Wire();
    if (result != Result::Ok) { eat.Shutdown(); drop.Shutdown(); return result; }
    notice = sink;
    pick = picked;
    wired = true;
    return Result::Ok;
}

Result SetMask(unsigned value) {
    if (!wired) return Result::Unsupported;
    value &= AllBits;
    // 書く前に今の語が期待どおりか確かめる。違えば何も変えない。
    for (auto &n : native) {
        if ((mask & n.bit) == (value & n.bit)) continue;
        std::uint32_t word;
        const std::uint32_t expected = (mask & n.bit) ? Nop : n.patch.Original();
        if (!n.patch.ReadSingleWord(word) || word != expected) return Result::Failed;
    }
    for (auto &n : native) {
        if ((mask & n.bit) == (value & n.bit)) continue;
        if (n.patch.Set((value & n.bit) != 0) != Result::Ok) return Result::Failed;
        mask = (mask & ~n.bit) | (value & n.bit);
    }
    mask = value;
    return Result::Ok;
}
unsigned Mask() { return mask; }

void Shutdown() {
    mask = 0;
    building = shownScreen = nullptr;
    extraCount = 0;
    batch.Shutdown();
    eat.Shutdown();
    drop.Shutdown();
    notice = nullptr;
    pick = nullptr;
    wired = false;
}
} // namespace gohan::game::inventory_options
