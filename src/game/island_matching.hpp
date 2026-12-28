#pragma once

namespace gohan::game::island_matching {
bool Wire();
// 一覧の生成前に呼ぶ。駅などの既存の純正実体を借りるか、自分の実体を準備する。
bool Prepare();
bool Available();
// 一覧の破棄完了後にのみ呼ぶ。場面遷移中など、安全に返せない時は false。
bool Release();
} // namespace gohan::game::island_matching
