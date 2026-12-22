#pragma once
#include <cstdint>

// スタイル変更の画面で鳴らすゲームの効果音の番号。
namespace gohan::game::style_sound {
inline constexpr std::uint32_t SoundOpen = 0x010003C2, SoundTouch = 0x01000398, SoundPick = 0x01000413, SoundColor = 0x01000449;
inline constexpr std::uint32_t SoundToHair = 0x01000417, SoundToFace = 0x01000412, SoundMode = 0x010004E1; // SoundMode は両方で重ねる
inline constexpr std::uint32_t SoundDecide = 0x0100038F, SoundCancel = 0x01000391, SoundNext = 0x0100039C, SoundPrevious = 0x0100039D;
inline constexpr std::uint32_t SoundHeadOff = 0x010003DF, SoundHeadOn = 0x010003DE; // 頭の小物を外す・着ける
} // namespace gohan::game::style_sound
