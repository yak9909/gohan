#include "game/pocket_items.hpp"
#include "game/hook_batch.hpp"
#include "game/item_names.hpp"
#include "game/hidden_icons.hpp"
#include "game/lyt/icon_cache.hpp"
#include "game/memory.hpp"
#include "game/pocket_screen.hpp"
#include <cstring>

namespace gohan::game::items {
namespace {
bool pocketReady = false, hiddenReady = false;
bool namesSettled = false;
std::uint32_t iconGeneration = 0;
HiddenMode mode = HiddenMode::Hide;
generated::AcnlPlayerInventoryFinanceF010 *Player() {
    return reinterpret_cast<generated::AcnlPlayerInventoryFinanceF010 *(*)()>(generated::Save_GetCurrentPlayer_addr)();
}
bool Empty(const generated::ItemID *item) { return reinterpret_cast<int (*)(const generated::ItemID *)>(generated::Item_IsEmpty_addr)(item) != 0; }
int Find(void *inventory) { return reinterpret_cast<int (*)(void *)>(generated::Inventory_FindEmptySlot_addr)(inventory); }
void Init(generated::ItemID *item, std::uint16_t id) {
    reinterpret_cast<generated::ItemID *(*)(generated::ItemID *, unsigned)>(generated::Item_InitWithId_addr)(item, id);
}
void *IconGrid() {
    auto *screen = ActivePocketScreen();
    return screen ? static_cast<void *>(screen->item_drag_window) : nullptr;
}
void LoadIcon(void *grid, unsigned slot) { reinterpret_cast<int (*)(void *, unsigned)>(generated::vc_LOADICON_addr)(grid, slot); }
const PocketAccess access{Player, Empty, Find, Init, IconGrid, LoadIcon};
const PatchWord words[] = {{generated::PocketHidden_addr, 0xE1A00000u, generated::PocketHidden_crc32}};
PatchSet hidden(NativePatchMemory(), words);
const CodeCheck iconCheck[] = {{generated::PocketLoadIcon_addr, 4, generated::PocketLoadIcon_crc32}};
}
bool WirePocket() {
    const CodeCheck checks[] = {
        iconCheck[0],
        {generated::CurrentSaveEntry_addr, 4, generated::CurrentSaveEntry_crc32},
        {generated::PocketInit_addr, 4, generated::PocketInit_crc32},
        {generated::PocketEmpty_addr, 4, generated::PocketEmpty_crc32},
        {generated::PocketFindEmpty_addr, 4, generated::PocketFindEmpty_crc32},
    };
    pocketReady = VerifyNative(checks);
    return pocketReady;
}
void ShutdownPocket() { pocketReady = false; }
bool ReadPocket(std::array<std::uint32_t, 16> &out) {
    const auto *player = pocketReady ? Player() : nullptr;
    if (!player) return false;
    static_assert(sizeof(player->pocket) == sizeof(out));
    std::memcpy(out.data(), player->pocket, sizeof(out));
    return true;
}
Result AddPocket(std::uint16_t id, int *slot) { return pocketReady ? AddPocket(access, id, mode, slot) : Result::Unsupported; }
bool WireHidden() {
    if (!VerifyNative(iconCheck)) return false;
    PausedGame pause;
    hiddenReady = hidden.Wire() == Result::Ok;
    // 自前表示のアイコンのフックもここで（ゲームのスレッドからはかけない）。失敗しても表示・非表示は使える。
    if (hiddenReady) WireHiddenIcons();
    return hiddenReady;
}
Result SetHidden(HiddenMode value) {
    if (!hiddenReady || (value == HiddenMode::Custom && !NamesHookReady())) return Result::Unsupported;
    const auto result = hidden.Set(value != HiddenMode::Hide);
    if (result != Result::Ok) return result;
    SetHiddenIcons(value == HiddenMode::Custom); // 使えなくても、名前は自前の物を出す
    const bool changed = mode != value;
    mode = value;
    SharedNames().SetCustom(value == HiddenMode::Custom);
    if (changed) RefreshPocket(access);
    return Result::Ok;
}
HiddenMode GetHidden() { return mode; }
void PollHidden() {
    const bool loaded = PollHiddenIcons();
    const bool namesNow = SharedNames().Settled();
    const bool namesChanged = namesNow && !namesSettled;
    namesSettled = namesNow;
    const auto &cache = lyt::SharedIconCache();
    const bool cacheChanged = iconGeneration != cache.Generation() && cache.Data();
    iconGeneration = cache.Generation();
    // 表・arc・描画の導入の順序によらず、使えるようになった次のフレームで反映する。
    if (mode == HiddenMode::Custom && (loaded || namesChanged || cacheChanged)) RefreshPocket(access);
}
void ShutdownHidden() {
    PausedGame pause;
    const bool wasShown = mode != HiddenMode::Hide;
    SharedNames().SetCustom(false);
    SetHiddenIcons(false);
    hidden.Shutdown();
    mode = HiddenMode::Hide;
    if (hiddenReady && wasShown) RefreshPocket(access);
    ShutdownHiddenIcons();
    hiddenReady = false;
}
} // namespace gohan::game::items
