#pragma once
#include "game/item_model.hpp"
#include <array>

// カタログの上画面（メニューの 3D の場面）に、SD のモデルを 1 つ出して回す。開発版だけ。ゲームのスレッドから呼ぶ。
// 渡すのは item_model::Inspect に通ったモデルだけ。ゲームの組み立ては中身を疑わないので、通っていない物は落ちる。
namespace gohan::game::model_preview {
// 画面に収めるための、中心と半径（モデルの座標）。
struct Bounds { std::array<float, 3> centre{}; float radius = 0; };
Bounds Measure(const std::uint8_t *data, std::size_t size);
// 原点を中心に、同じ大きさに見えるように拡大し、縦の軸で回した行列（3x4、行の順）。
std::array<float, 12> Turn(const Bounds &bounds, std::uint16_t angle);

enum class Outcome { Ok, NoRoom, Failed };
bool Wire();
bool Empty();                                 // 何も持っていない
Outcome Build(const item_model::Model &model); // Empty の時だけ
void Step(bool visible);                      // 毎フレーム。visible の間だけ出す。捨てる物は、描き終わってから返す
void Drop();                                  // 今の物を捨て始める
void Shutdown();
} // namespace gohan::game::model_preview
