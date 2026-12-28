#pragma once
#include "game/kanji_engine.hpp"
#include <cstdint>
#include <span>

// 漢字変換の窓口。専用のスレッドで、用意（1 回だけ）と変換を行う。
// Wire・Shutdown・StopForExit のほかは、ゲームのスレッドだけが呼ぶ。待つことは無い。
namespace gohan::core { class TextWriter; }
namespace gohan::game::kanji {
struct Report {
    Failure failure = Failure::None, prepare_failure = Failure::None;
    std::uint32_t prepare_ms = 0, convert_ms = 0; // 今回の仕事でかかった時間（用意をしなければ 0）
    bool converted = false;                       // 用意だけの仕事では false
    // 開発版: 今回確保を試す前と、全領域が揃った（失敗なら返した）後の合計・最大の塊。
    bool measured = false;
    std::uint32_t free_kib = 0, largest_kib = 0;
    std::uint32_t after_free_kib = 0, after_largest_kib = 0;
    std::uint32_t resident_bytes = 0, peak_resident_bytes = 0;
    Usage usage;
    unsigned blocks = 0; // 成功時の4領域または代替5領域
};
// 専用のスレッドを作る。プラグインのスレッドから 1 回だけ呼ぶ。
bool Wire();
// 動いている仕事が無い時だけ受け付ける。用意が済んでいれば Preload は何もせず false。
bool Preload();
bool Request(std::span<const char16_t> reading); // 用意がまだなら、先に用意する
// 仕事が終わっていれば 1 回だけ true。
bool Poll(Report &report);
bool Busy();
bool Resident();
// 最後に成功した変換の候補。次の Preload・Request・Release まで有効。無ければ nullptr。
const Output *Candidates();
// 全領域（合計約 3.9 MiB）を返す。仕事の途中は false（後で呼び直す）。
bool Release();
// 終了の合図のスレッドから呼ぶ。新しい仕事を断り、動いている仕事を時間を限って待つ。
void StopForExit();
void Shutdown();
#ifdef GOHAN_DEV
// 最後に完了した測定と現在の保持量。状態メニューのスレッドからも読める。
void AppendStatus(core::TextWriter &writer);
#endif
} // namespace gohan::game::kanji
