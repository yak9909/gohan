#pragma once
#include <cstdint>

// 普通のチャットの漢字変換。未確定の字（無ければ選択範囲）が変わるたびに候補を取り、候補欄に出す。
// 全部ゲームのスレッド。
namespace gohan::features::kanji::ime {
// 項目が有効な間、毎フレーム呼ばれる。hotkey は Enter の代わり。
void Seen(bool holding, std::uint16_t hotkey);
void SeenComposition(bool holding, std::uint16_t hotkey);
bool Enabled();
bool Wire();
void Shutdown();
} // namespace gohan::features::kanji::ime
