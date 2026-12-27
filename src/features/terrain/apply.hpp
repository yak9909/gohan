#pragma once
#ifdef GOHAN_DEV
#include "game/terrain.hpp"
#include "menu/binding.hpp"
#include <vector>

// 地形エディターが選んだ地形を、すぐに村で見せる。Keep で控えを取って決め、Cancel で開いた時の地形へ戻す。結果は通知で知らせる。
namespace gohan::features::terrain {
namespace preview {
void Begin(const game::terrain::Map &now, const std::vector<std::uint32_t> &bytes); // bytes: 番号ごとのモデルの大きさ
void Want(const game::terrain::Map &map);
void Keep();
void Cancel();
bool Busy(); // 前の分を、決めているか戻している途中
}
const char *Text(game::terrain::Refusal why);
} // namespace gohan::features::terrain
#endif
