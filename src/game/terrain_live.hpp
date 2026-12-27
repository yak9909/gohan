#pragma once
#include "game/terrain_rules.hpp"
#include <cstdint>
#include <span>

// 村の区画を、部屋にいるまま替えるための、ゲームの呼び出し。流れは terrain_rules の LiveSwap。全部ゲームのスレッドから呼ぶ。
namespace gohan::game::terrain {
// 今は替えられない理由。Cells・Shadows は、区画か影の用意が終わるのを待てばよい。
enum class Blocked : std::uint8_t { None, Unsupported, Heaps, Cells, Shadows };
// 残りのメモリ（続いた空き、バイト）。調べられない物は 0。
struct LiveRoom {
    std::uint32_t models = 0, display = 0, shadows = 0;
    unsigned cells_ready = 0, shadows_ready = 0, two_at_once = 0; // ゲームの印。上から、全区画の準備・影の用意・影を 2 つずつ作る
    unsigned bare = 0; // 空きが足りず、影を作れなかった区画の数
};

struct LiveNative {
    using CellList = std::span<const std::uint8_t>;
    bool (*write)(const Map &) = nullptr; // 番号を書き、高さ・地面の種類・足元を作り直す
    bool (*leaving)() = nullptr;          // 部屋の移動が始まっている
    static bool Alive();
    bool Leaving() const { return leaving(); }
    static void Hide(CellList cells);
    static void HideMore(CellList cells); // 替えている途中に、ほかの区画も
    static void Show(CellList cells);
    bool Write(const Map &map) const { return write(map); }
    static void Destroy(CellList cells);
    static bool Fits(std::uint32_t bytes);
    static void Allow(unsigned cell);
    static CellState State(unsigned cell);
    static void Drop(unsigned cell); // 読めなかった区画を、読む前に戻す
    static void Finish(CellList cells, CellList changed); // cells: 影を作り直す。changed: 足元の物を作り直す
    static void Forget();
};
bool WireLive();
void ShutdownLive();
void StepLive(); // 毎フレーム。止めた読み込みは、部屋が無くなったら忘れる
Blocked CanLive(); // None なら替えられる
LiveRoom ReadLiveRoom();
} // namespace gohan::game::terrain
