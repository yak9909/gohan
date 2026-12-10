#pragma once
#include "game/building_highlight.hpp"

// 選んだ建物を光らせる部品。要求がある間・光らせている間だけ毎フレームの接続に載る（使わない時は呼ばれない）。
// 建物の操作（置く・消す・動かす）の後に付け直すので、操作より後の段で動く。
namespace gohan::world::Highlight {
void Select(std::uint16_t id, std::uint8_t x, std::uint8_t y);
void Clear();
void SetStyle(std::uint32_t colour, int tint); // tint が負ならメニューの値
bool Active();
unsigned MaterialCount();
} // namespace gohan::world::Highlight
