#pragma once
#include <cstddef>
#include "ui_values.hpp"

namespace gohan::core::limits {
// main.cpp で足す機能の数（開発版で 49）。あふれると起動の途中で抜けて止まる。数は tests/tools/test_registration_limits.py が見る。
inline constexpr std::size_t Features = 64;
inline constexpr std::size_t FrameSteps = 40;
// P4a-2 後: 既存12本、カーソル、村の物体の描画登録の見直しで最大14本。P5b の移動の複製（出している間だけ）で 15 本。
// P6a の持ち物の選択肢で 16 本。P6b のチャットコマンドで 17 本。P7a の持ち物のゴミ箱で 18 本。
// P7b の室内カメラで 19 本。P7c の模様替えで 20 本。P7d の内装と複製で 21 本。
// P8 のスタイル変更で 22 本。P9 の漢字変換で 24 本。プレイヤーの切り替えで 25 本。持ち物から選ぶ項目で 26 本。開発版だけの 3 本（変換の時間の測定・カーソルとモデルの項目・モデルの表示）で 29 本。その後の開発版の項目（アニメ・モデル・部屋を移る間の値・地形・屋外の画角）で 34 本。ドロップ方法で 35 本。
inline constexpr std::size_t RegisteredFrameSteps = 35;
// CTRPF のフック（hook_native の枠）: 名前 1、ボツアイコン 3、ドロップ方法 1、しずえ 1、カタログのドラッグ 1、
// 下画面 1、P6a の持ち物の選択肢 5、P6b のチャット 3、P6c のクローゼット 4、P7a の持ち物のゴミ箱 3、P7b の室内カメラ 2、P7c の家具リスト 1、P8b のプレイヤーの複製 1、P9b のキーの更新 1、チャットの残り 1、上画面のメニュー 1 で 30 本。開発版だけの住民の項目 4・モデル 1・アニメ 1・平らな地面 2 で、合わせて 38 本まで。2 本の余り（ソースの HookSpec を数えると 37 本）。
inline constexpr std::size_t GameHooks = 40;
// 村の物体の描画ノードのコールバック2欄。CTRPF のコードフックとは別枠。
inline constexpr std::size_t WorldCallbackSlots = 2;
inline constexpr std::size_t WorldResidentBytes = 256;
inline constexpr std::size_t WorldResourceBytes = 32768;
// カーソルの体 5 つ（普通・薄い 3 種・印、1 つ 6 KB）＋描画ノード 2 KB×2＋余裕 16 KB。
inline constexpr std::size_t WorldInstanceBytes = 6144 * 5 + 2048 * 2 + 16384;
inline constexpr std::size_t WorldParentReserveBytes = 49152;
inline constexpr std::size_t WorldPositions = 256;
inline constexpr unsigned WorldShutdownPolls = 120;
// 作業の Task は共通 I/O 1 本と、既存のメニュー保存 1 本。漢字変換は別に、低い優先度の専用のスレッドを使う。
inline constexpr std::size_t WorkerTasks = 2;
inline constexpr std::size_t Jobs = 16;
inline constexpr std::size_t CodeWords = 512;
inline constexpr std::size_t ReadableRegions = 32;
static_assert(RegisteredFrameSteps <= FrameSteps);
inline constexpr std::size_t StatusText = 4096;
// 入力の遮断。所有者の枠は内蔵の SELECT 用も含む。
inline constexpr std::size_t InputBlockOwners = 26;
inline constexpr unsigned InputDeferWindowMs = 300;
// メニュー（src/menu/）。項目数は codegen の上限と同じにする。
inline constexpr std::size_t MenuItems = 208;
// 通知の題と本文（UTF-8 のバイト、終端を含む）。最長はチャットコマンドの日時の誤り（107 B）。
inline constexpr std::size_t MenuText = 112;
// 次の起動に残す物の形式の大きさの上限（バイト）。codegen が spec の全項目から計算した大きさがこれに収まることを検査する。
inline constexpr std::size_t PersistBytes = 16384;

// 自前描画の予算。上画面の板・文字枠・記録量は CA2 の設計表から取る。
// ゲーム側の構造体やヒープの大きさとは独立。
inline constexpr std::size_t RendererRects = design::ca2::Budget::Rects;
inline constexpr std::size_t RendererBottomRects = 96; // 数字のキーボードが 89 枚使う
inline constexpr std::size_t RendererTexts = design::ca2::Budget::Texts;
inline constexpr std::size_t RendererChars = 28;
inline constexpr std::size_t RendererCommands = RendererRects + RendererTexts;
// 画面ごとの記録用コマンドリストの大きさ（バイト）と、記録量の上限に使う割合。
inline constexpr std::size_t RendererRecordBytes = design::ca2::Budget::RecordBytes;
inline constexpr std::size_t RendererRecordPercent = 80;
// コマンドリストが持つ GPU 提出の項目数。
inline constexpr int RendererQueueEntries = 16;
// 文字の枠（TextBox）の最大字数。昇順に並べ、文字列は入る中で最小の空き枠を使う。
// 17〜28字は56枠。総数88で退場中を含む8通知・切り替え中の行・説明・影を収める。
inline constexpr auto RendererSlotChars = [] {
    std::array<unsigned, RendererTexts> result{};
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = design::ca2::Budget::SlotChars[i];
    return result;
}();
// 全画像を導入時に一括確保し、開閉で借り直さない。
#ifdef __3DS__
// 製品の字形は数字の書体だけ（256×16 の A4）。名前の字はゲームの書体を借りる。
inline constexpr std::size_t RendererFontTextureBytes = 2048;
#else
// PC のプレビューと試験の代役（美咲入り、256×256 の A4）。
inline constexpr std::size_t RendererFontTextureBytes = 32768;
#endif
inline constexpr std::size_t RendererUiTextureBytes = 33280;
inline constexpr std::size_t RendererWindowTextureBytes = 32768;
inline constexpr unsigned RendererSelectionSurfaces = 10;
inline constexpr unsigned RendererSelectionIdlePresents = 8;
inline constexpr std::size_t RendererSelectionSurfaceBytes = 2048;
// プラグイン側のコマの保存。GPU画像の予算へは加えない。
inline constexpr unsigned RendererSelectionPhases = 150;
inline constexpr std::size_t RendererSelectionFrameBytes = 182 * 11 / 2;
inline constexpr std::size_t RendererSelectionCacheBytes = RendererSelectionFrameBytes * RendererSelectionPhases;
static_assert(RendererSelectionCacheBytes == 150150);
inline constexpr std::size_t RendererTextureBytes = RendererFontTextureBytes + RendererUiTextureBytes +
    RendererWindowTextureBytes + RendererSelectionSurfaceBytes * RendererSelectionSurfaces;
inline constexpr unsigned RendererGameAllocationSlack = 1024;
inline constexpr unsigned RendererIconCacheBytes = 32768;
// キーボードの空白のキーの絵の写し（通常・押下）。PC の試験は写さない。
#ifdef __3DS__
inline constexpr unsigned RendererKeyPictureBytes = 16384;
#else
inline constexpr unsigned RendererKeyPictureBytes = 0;
#endif
inline constexpr unsigned RendererResidentHeapLimit = 153088;
inline constexpr unsigned RendererGameHeapLimit = RendererResidentHeapLimit;
static_assert(RendererTextureBytes == 119296 - 32768 + RendererFontTextureBytes);
static_assert(RendererTextureBytes + RendererIconCacheBytes + RendererKeyPictureBytes + RendererGameAllocationSlack <= RendererResidentHeapLimit);
static_assert(RendererSelectionSurfaces >= RendererSelectionIdlePresents + 2);
inline constexpr unsigned RendererHeapSampleFrames = 30;
// カタログは最大512行、文字と語は表示時に確保し、閉じたら返す。
inline constexpr unsigned CatalogRows = 512;
inline constexpr unsigned NativePanelRetireFrames = 3;
inline constexpr unsigned NativePanelCommandBytes = 0x8000 + 0xB000 + 8 * 0x5510;
inline constexpr unsigned NativePanelLayoutReserveBytes = 65536;
inline constexpr unsigned NativePanelResourceReserveBytes = 65536;
} // namespace gohan::core::limits
