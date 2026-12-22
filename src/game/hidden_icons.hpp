#pragma once
#include "game/hidden_icon_archive.hpp"
#include "game/item_names.hpp"
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"

namespace gohan::game::items {
const std::uint8_t *SelectHiddenIcon(bool on, unsigned kind, std::uint16_t id, const HiddenEntry *entry,
                                     const HiddenIconArchive &archive);
bool WriteHiddenIcon(generated::NwLytMaterial &material, std::uint32_t physical,
                     generated::nwlyt_TexMap_UpdateGpuRegs_t update);
// 起動時（gohan のスレッド、ゲームを止めている間）に一度だけ呼ぶ。フックをかけておく。
Result WireHiddenIcons();
// 印だけを切り替える（ゲームのスレッドから呼んでよい）。フックが無ければゲームのアイコンのまま。
void SetHiddenIcons(bool on);
bool PollHiddenIcons(); // 読み込み完了を一度だけ返す。
bool HiddenIconsSettled();
bool HiddenIconsAvailable(); // フックが入っていて、絵も読めた
void ShutdownHiddenIcons();
} // namespace gohan::game::items
