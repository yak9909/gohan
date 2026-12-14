#pragma once
#include "ui/renderer/renderer.hpp"

namespace gohan::ui::renderer::detail {
// 帯の 2 つの画像の指示の印（Command::slot。画像の指示は文字の枠を使わないので、枠の番号と重ならない値）。
inline constexpr std::uint8_t SelectionFirst = 0xF0, SelectionSecond = SelectionFirst + 1;
static_assert(core::limits::RendererTexts <= SelectionFirst);
// 導入時に合成して持つ150コマのうち、その位相の1コマ（Morton 順の実画素、1,001 B）。
const std::uint8_t *SelectionFrame(unsigned phase);
// PC のプレビューだけ。実機はゲームの描画用ヒープの面へ直接コピーする。
void StoreSelection(unsigned slot, const std::uint8_t *packed);
// 導入時に150コマを合成した時間（マイクロ秒）。
unsigned SelectionPrepareMicros();
struct SelectionTiming {
    std::uint64_t totalMicros = 0;
    // 毎フレームのコピー（と実機では排出）の時間。
    unsigned samples = 0, lastMicros = 0, maxMicros = 0, unavailable = 0;
    unsigned prepareMicros = 0;
};
SelectionTiming ReadSelectionTiming();
} // namespace gohan::ui::renderer::detail
