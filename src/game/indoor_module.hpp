#pragma once
#include <cstdint>

// 家の中でだけ読み込まれる、ゲームの動的モジュール（模様替えの画面と、家具の記録）。読み込む場所は毎回変わる。
// 全部ゲームのスレッドから呼ぶ。
namespace gohan::game::indoor_module {
// 模様替えの画面のモジュールの先頭。読み込まれていない・知っている版と違う時は 0。
std::uintptr_t Base();
// 家具の記録のモジュールの先頭。同じ条件で 0。
std::uintptr_t FurnitureBase();
// 模様替えの画面の本体。出ていない時は 0。
std::uintptr_t Editor();
// 模様替えの画面が出ている（入場・操作中・共通ボタンの出入り。退場の途中は含まない）。
bool EditorOpen();
// そのうち、操作を受け付けている間だけ。
bool EditorNeutral();
// 範囲選択が控えている指の始点と今の点を消す。自前のボタンを押した指で、範囲が決まらないようにする。
void CancelRangeTouch();

// 以下はモジュールの先頭からの関数の位置。Base・FurnitureBase が 0 でない間だけ使える。
namespace editor_code {
inline constexpr std::uint32_t ChipDrag = 0x422C4, ChipDrop = 0x42450, ChipOut = 0x4304C; // チップの状態の毎フレームの関数
inline constexpr std::uint32_t ChipSetup = 0x43160;       // (チップ, チップの資源, 家具の記録) 使い始める
inline constexpr std::uint32_t ChipRestoreRoot = 0x2F77C; // (チップ) 自分の根へ付け直す
inline constexpr std::uint32_t ChangeState = 0x2ED80; // (物, 状態の関数, 0) 状態を替える
inline constexpr std::uint32_t FurnitureManagerLiteral = 0x42440; // 家具の管理役のポインタの番地が入っている語
} // namespace editor_code
namespace furniture_code {
inline constexpr std::uint32_t RecordGet = 0x1D244;     // (番号 *) → 家具の記録
inline constexpr std::uint32_t RecordIsAlive = 0x1EDEC; // (番号 *) → 使われているか
} // namespace furniture_code
} // namespace gohan::game::indoor_module
