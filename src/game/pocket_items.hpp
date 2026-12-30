#pragma once
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"
#include <array>

namespace gohan::game::items {
inline constexpr std::uint16_t EmptyPocketItem = 0x7FFE; // 空の枠を表す番号。入れる物には使えない
enum class HiddenMode { Hide, Show, Custom };
struct PocketAccess {
    generated::AcnlPlayerInventoryFinanceF010 *(*player)();
    bool (*empty)(const generated::ItemID *);
    int (*findEmpty)(void *);
    void (*init)(generated::ItemID *, std::uint16_t);
    void *(*iconGrid)();
    void (*loadIcon)(void *, unsigned);
};
int FindPocketSlot(const PocketAccess &, generated::AcnlPlayerInventoryFinanceF010 &, HiddenMode);
// 空の番号と 0x7FFF を越える番号は断る。slot があれば入れた枠の番号（0〜15）を返す。
Result AddPocket(const PocketAccess &, std::uint16_t id, HiddenMode, int *slot = nullptr);
void RefreshPocket(const PocketAccess &);
bool WirePocket();
void ShutdownPocket();
Result AddPocket(std::uint16_t id, int *slot = nullptr);
bool ReadPocket(std::array<std::uint32_t, 16> &out); // 今のプレイヤーの持ち物。空きは EmptyPocketItem
bool WireHidden();
void ShutdownHidden();
Result SetHidden(HiddenMode mode);
void PollHidden();
HiddenMode GetHidden();
} // namespace gohan::game::items
