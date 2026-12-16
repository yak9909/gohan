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
// さらに、選んだ物・まとめた物・ボタンの処理も残っていない。
bool EditorIdle();
// 画面の毎フレームの処理を、何もしない関数に替えて止める（絵は出たまま）。操作を受け付けている間だけ始められる。
// 止めている間も EditorOpen は true、EditorNeutral は false。画面が無くなったら、止めていない扱いになる。
bool Freeze();
bool Frozen();
void Unfreeze();
// 範囲選択が控えている指の始点と今の点を消す。自前のボタンを押した指で、範囲が決まらないようにする。
void CancelRangeTouch();

// 以下はモジュールの先頭からの関数の位置。Base・FurnitureBase が 0 でない間だけ使える。
namespace editor_code {
inline constexpr std::uint32_t ChipDrag = 0x422C4, ChipDrop = 0x42450, ChipOut = 0x4304C; // チップの状態の毎フレームの関数
inline constexpr std::uint32_t ChipSetup = 0x43160;       // (チップ, チップの資源, 家具の記録) 使い始める
inline constexpr std::uint32_t ChipRestoreRoot = 0x2F77C; // (チップ) 自分の根へ付け直す
inline constexpr std::uint32_t ChangeState = 0x2ED80; // (物, 状態の関数, 0) 状態を替える
inline constexpr std::uint32_t ChipSelect = 0x429BC;    // 触れて選んだチップの、状態の毎フレームの関数
inline constexpr std::uint32_t ChipCancelSelect = 0x432DC; // (チップ) 選んだのを取り消す
inline constexpr std::uint32_t EndSelect = 0x3CEA8;     // (画面) 選んだチップを手放す
// チップを全部作り直す手順: 使用中の物を親から外し、片付け、枠を初めの状態へ戻し、家具の記録から作る。
inline constexpr std::uint32_t ChipUnlink = 0x2FC50, ChipRelease = 0x43294; // (チップ)
inline constexpr std::uint32_t ChipConstruct = 0x4355C, ChipInit = 0x433E4; // (チップ)
inline constexpr std::uint32_t CreateChips = 0x3CC08;                       // (画面)
inline constexpr std::uint32_t FurnitureManagerLiteral = 0x42440; // 家具の管理役のポインタの番地が入っている語
} // namespace editor_code
namespace furniture_code {
inline constexpr std::uint32_t RecordGet = 0x1D244;     // (番号 *) → 家具の記録
inline constexpr std::uint32_t RecordIsAlive = 0x1EDEC; // (番号 *) → 使われているか
} // namespace furniture_code
} // namespace gohan::game::indoor_module
