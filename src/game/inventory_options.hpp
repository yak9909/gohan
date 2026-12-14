#pragma once
#include "game/inventory_options_rules.hpp"
#include "game/patch_set.hpp"

// 持ち物の品を選んだ時のゲームの選択窓に、自前の行（複製・ラッピング・収納する・ローンを返す）を足し、
// ゲーム自身の「たべる」「じめんにおく」の行を本来出ない時にも出す。
namespace gohan::game::inventory_options {
constexpr unsigned EatBit = 1u << 4, DropBit = 1u << 5, AllBits = 0x3F;
enum class Notice { PocketFull, StorageFull, BankFull };
// 自前の行の処理の失敗（ゲームのスレッドから呼ぶ）。
using NoticeSink = void (*)(Notice);
// 起動時（ゲームを止めた間）に呼ぶ。フックはここで全部かけ、項目の値はフックの中で見る。
Result Wire(NoticeSink sink);
// ゲームのスレッドから。たべる・じめんにおく の語が期待と違えば Failed で何も変えない。
Result SetMask(unsigned mask);
unsigned Mask();
void Shutdown();
} // namespace gohan::game::inventory_options
