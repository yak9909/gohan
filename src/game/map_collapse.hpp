#pragma once
#include "game/generated/api.hpp"
#include "game/input_hook.hpp"
#include <cstdint>

namespace gohan::game::map_collapse {
struct Map {
    std::uintptr_t part=0;
    generated::SsysMaLayoutNode *layout=nullptr;
    generated::NwLytPane *pane=nullptr;
    unsigned kind=6;
};
// 現在の地図の部品のみ。そのフレーム内で使い、保持しない。
Map CurrentMap();
bool Wire();
void Shutdown();
bool Available();
bool SetEnabled(bool on);
bool Active();
// ゲームのフレームでのみ呼ぶ。下画面を借りている最中はfalse。
void Refresh(bool allowed);
// 既存の入力の遮断前に呼び、地図が捕まえたタッチのみ遮断へ加える。
bool FilterTouch(const InputSnapshot &input,bool unavailable);
bool TouchReserved();
// 上画面のネイティブ描画終了後、通知の記録・再生前に呼ぶ。
void DrawMiniMap(int display);
}
