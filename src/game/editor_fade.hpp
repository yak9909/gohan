#pragma once
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"
#include <cstdint>

// 家具リストを開いている間、模様替えの画面の部品（台紙・チップ・範囲選択）と上段のタブを薄くする。
// 描く直前に不透明度だけを掛け、描いたら戻す。部品の値は変えたままにしない。
namespace gohan::game::editor_fade {
Result Wire(); // 起動時（ゲームを止めた間）。フック 1 本
// ゲームのスレッドから毎フレーム。tabs は自前の上段のタブ。alpha 255 = そのまま。
void Set(std::uintptr_t editor, generated::SsysMaLayoutNode *tabs, std::uint8_t alpha);
void Clear(); // 元の濃さへ戻し、控えを返す
void Shutdown();
} // namespace gohan::game::editor_fade
