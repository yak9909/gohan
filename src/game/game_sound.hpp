#pragma once
#include <cstdint>

// ゲームの効果音（屋外でも読まれている組の音）。ゲームのスレッドから呼ぶ。
namespace gohan::game::sound {
// 範囲選択の音（屋外で常に読まれている組から、模様替えの範囲選択と同じ役割の音）。
inline constexpr std::uint32_t RangeStart = 0x01000452; // 範囲を引き始めた（デザインの線を引き始める音）
inline constexpr std::uint32_t RangeStep = 0x010003A6;  // 終点が格子線 1 本動いた（スクロールのつまみの音、音程つき）
inline constexpr std::uint32_t SelectOn = 0x01000403;   // 選んだ（持ち物の印を付ける音）
inline constexpr std::uint32_t SelectOff = 0x01000404;  // 選択を解いた（持ち物の印を外す音）
inline constexpr std::uint32_t PickUp = 0x01000401;     // 持ち上げた（持ち物を掴む音）
inline constexpr std::uint32_t Put = 0x01000402;        // 置いた（持ち物を置く音）
inline constexpr std::uint32_t Invalid = 0x0100039A;    // 置けない（押せないボタンの音）
inline constexpr std::uint32_t CarryStep = 0x01000405;  // 行き先が変わった（持ち物の枠を移る音、音程つき）
// 漢字変換の自前のキー: 全選択・解除（キー配列の切り替えの音）、左右（後退の音）。
inline constexpr std::uint32_t KeySelectAll = 0x010003E0, KeyMove = 0x010003DA;
// 共通のボタンやタブを決めた・やめた（ゲームの選択肢と同じ音）。
inline constexpr std::uint32_t Decide = 0x0100038E, Cancel = 0x01000392;
inline constexpr std::uint32_t DialogOpen = 0x010003C0; // 確認の窓が開いた
inline constexpr std::uint32_t TabOpen = 0x010003F2; // 下画面のメニューのタブを開いた
// スクロールバー: つまみを掴んだ・溝に触れた・矢印（+1 は押し続けの 2 回目から）。
inline constexpr std::uint32_t ScrollGrab = 0x010003A4, ScrollTrack = 0x010003A7, ScrollUp = 0x010003A8, ScrollDown = 0x010003AA;
void Play(std::uint32_t id);
// 新しく鳴らす効果音を止める（鳴っている音は続く）。false で止める前の状態へ戻す。
void Suspend(bool on);
// 位置で音程・定位が変わる鳴らし方（引く・動かす音）。鳴らせる状態でなければ普通に鳴らす。world_x は村の世界の x。
void PlayPitched(std::uint32_t id, float world_x);
} // namespace gohan::game::sound
