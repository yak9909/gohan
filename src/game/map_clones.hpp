#pragma once
#include <cstdint>
#include <span>

// マップエディターの移動の複製（上画面）。運んでいる物を、行き先のマスの地面から少し浮かせ、薄い白・半透明で描く。
// 体は村の物体の資源から作り、モデルの種類ごとに 1 つ。自前の描画ノードが体ごとに行列を変えて何か所にも描く。
// 全部ゲームのスレッドで呼ぶ。
namespace gohan::game::map_clones {
inline constexpr unsigned MaxClones = 128;
// item = マスの値（旗ごと）、(x, y) = 行き先のマス、(src_x, src_y) = 元のマス（そこに村の物体があればその資源を使う）。
struct Clone { std::uint32_t item; std::uint8_t x, y, src_x, src_y; };
// 毎フレーム。空なら描かず、何も描かないフレームが続いたら片付ける。場面が変わっていたら何も呼ばずに捨てる。
void Frame(std::span<const Clone>);
// 片付けが残っているか（Frame を空で呼び続ければ、数フレームで false になる）。
bool Active();
// 終了時: すぐ片付ける（描き終わるまで少し待つ）。
void Abandon();
} // namespace gohan::game::map_clones
