#include "game/field_touch.hpp"
#include "game/hook_batch.hpp"
#include "game/inventory_options_rules.hpp"
#include <CTRPluginFramework.hpp>
#include <cstring>

namespace gohan::game::field_touch {
namespace {
constexpr std::uint32_t Nop = 0xE1A00000u;
constexpr unsigned PocketSlots = 16;
constexpr std::uintptr_t AddToFirstEmpty = 0x003223AC, WriteSlot = 0x0032248C, ShowOffItem = 0x00650EA8;

// 拾い方: 「品がある・空でない」を確かめた直後の 1 語を、決めた拾い方の所へ飛ばす。
// その手前で飛ばすと、品の無いマスでも拾い始める。拾う時は、うまっている品だけはゲームの判定に任せる。
constexpr std::uintptr_t PickEntry = 0x00598A0C;
constexpr std::uint32_t ToTake = 0xEA00002Fu, ToDiscard = 0xEA000017u, ToClover = 0xEA00001Eu;
const PatchWord pick_word[] = {{PickEntry, ToTake, 0x6F904129u}};
// 見せびらかす: 拾い終わって立ち姿へ戻る所で、代わりに、拾った品を持ち上げる。持ち物に入れる所とマスを空ける所は、ふつうに通る。
const PatchWord show_words[] = {
    {0x0065565C, 0xE28D100Cu, 0xAA667347u}, // 2 つ目の引数 = 拾った品
    {0x00655668, 0xEBFFEE0Eu, 0xB8BF373Du}, // 立ち姿へ戻る → 品を持ち上げる
};
// 明かり: ボタンを出す所と使える所の「自分の家か」を、いつも「はい」にする（場所を問わない）。使える所は 1 つ目の判定を替え、自分の家と同じ道を通す。模様替えのボタンは増やさない。
// 家具: 「家具を禁じた部屋か」と「自分の家か」を飛ばす。「屋内か」だけは残す。屋外で「はい」を返すと、屋外の拾う・置くが家具の道に入って効かなくなる。
const PatchWord house_words[] = {
    {0x003269AC, 0xE3A00001u, 0xC8BA3D6Cu}, {0x00326774, 0xE3A00001u, 0x7FC1BB7Du},
    {0x005B3B68, Nop, 0x5E072EC7u}, {0x005B3B84, 0xEA000034u, 0x39224760u},
};
// 島の時だけ別の案内へ行く分かれ道。通信の種類の値は変えない（島の通信のほかの所も見ているため）。
const PatchWord friend_word[] = {{0x00336464, Nop, 0xBED859F4u}};
PatchSet pick(NativePatchMemory(), pick_word), show(NativePatchMemory(), show_words);
PatchSet house(NativePatchMemory(), house_words), island(NativePatchMemory(), friend_word);
bool pick_ready = false, house_ready = false, island_ready = false, keep_ready = false, keep = false;

// 持ち物の最初の空き枠に入れる。ゲームは、持てない品を断るか、番号が小さい品を「空」に直して書き、できた事にする。
__attribute__((noinline)) int OnAdd(std::uint8_t *pocket, const std::uint32_t *item, int lock, std::uint32_t *out) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (!keep || !pocket || !item || inventory_options::IsEmptyItem(*item)) return context.OriginalFunction<int>(pocket, item, lock, out);
    const std::uint32_t word = *item;
    std::uint32_t slots[PocketSlots];
    std::memcpy(slots, pocket, sizeof(slots));
    // ゲームは、ボツアイテムの入った枠も空きと数える。先に、本当の空きを使う。
    const int to = inventory_options::FindRawEmpty(slots, PocketSlots);
    if (to < 0) return context.OriginalFunction<int>(pocket, item, lock, out);
    const int result = reinterpret_cast<int (*)(void *, unsigned, const std::uint32_t *, int, std::uint32_t *)>(WriteSlot)(pocket, unsigned(to), item, lock, out);
    std::uint32_t written;
    std::memcpy(&written, pocket + 4 * to, 4);
    if (result && !inventory_options::IsEmptyItem(written)) return result;
    written = word & 0x3FFFFFFFu; // うまっている印などは、ゲームと同じく落とす
    std::memcpy(pocket + 4 * to, &written, 4);
    pocket[4 * PocketSlots + to] = std::uint8_t(lock);
    if (out) *out = written;
    return 1;
}
const HookSpec hooks[] = {{{AddToFirstEmpty, 32, 0x55A655EEu}, reinterpret_cast<std::uintptr_t>(OnAdd), HookKind::Mitm}};
const CodeCheck keep_checks[] = {{WriteSlot, 4, 0xE9B6D2FEu}};
const CodeCheck show_checks[] = {{ShowOffItem, 32, 0x3E73F598u}};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

bool Wire() {
    if (!IsSupportedTitle()) return false;
    pick_ready = VerifyNative(show_checks) && pick.Wire() == Result::Ok && show.Wire() == Result::Ok;
    house_ready = house.Wire() == Result::Ok;
    island_ready = island.Wire() == Result::Ok;
    keep_ready = VerifyNative(keep_checks) && batch.Wire() == Result::Ok;
    return pick_ready || house_ready || island_ready || keep_ready;
}
Result SetPick(Pick mode) {
    if (!pick_ready) return mode == Pick::Normal ? Result::Ok : Result::Unsupported;
    if (mode >= Pick::Count) return Result::Failed;
    const std::uint32_t words[] = {pick.Original(), ToTake, ToDiscard, ToClover, ToTake};
    const auto shown = show.Set(mode == Pick::ShowOff);
    return shown == Result::Ok ? pick.SetSingleWord(words[unsigned(mode)]) : shown;
}
Result SetKeepHidden(bool on) {
    keep = on && keep_ready;
    return keep == on ? Result::Ok : Result::Unsupported;
}
bool KeepHidden() { return keep; }
Result SetHouse(bool on) { return house_ready ? house.Set(on) : on ? Result::Unsupported : Result::Ok; }
bool House() { return house_ready && house.IsApplied(); }
Result SetIslandFriend(bool on) { return island_ready ? island.Set(on) : on ? Result::Unsupported : Result::Ok; }
bool IslandFriend() { return island_ready && island.IsApplied(); }
void Shutdown() {
    keep = false;
    batch.Shutdown();
    show.Shutdown();
    pick.Shutdown();
    house.Shutdown();
    island.Shutdown();
    pick_ready = house_ready = island_ready = keep_ready = false;
}
} // namespace gohan::game::field_touch
