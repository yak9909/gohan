#pragma once
#include "game/inventory_options_rules.hpp"
#include "game/patch_set.hpp"

// 持ち物の品を選んだ時のゲームの選択窓に、自前の行（複製・ラッピング・収納する・ローンを返す・じめんにうめる・みせびらかす・指定）を足し、
// ゲーム自身の「たべる」「じめんにおく」の行を本来出ない時にも出す。
namespace gohan::game::inventory_options {
enum class Notice { PocketFull, StorageFull, BankFull };
// 自前の行の処理の失敗（ゲームのスレッドから呼ぶ）。
using NoticeSink = void (*)(Notice);
// 「指定」で選んだ品の番号と旗（ゲームのスレッドから呼ぶ）。
using PickSink = void (*)(std::uint32_t item);
// 起動時（ゲームを止めた間）に呼ぶ。フックはここで全部かけ、項目の値はフックの中で見る。
Result Wire(NoticeSink sink, PickSink picked);
// ゲームのスレッドから。たべる・じめんにおく の語が期待と違えば Failed で何も変えない。
Result SetMask(unsigned mask);
unsigned Mask();
void Shutdown();
} // namespace gohan::game::inventory_options
