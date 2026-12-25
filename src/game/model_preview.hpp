#pragma once
#include "game/item_model.hpp"
#include "game/preview_pose.hpp"

// カタログの上画面（メニューの 3D の場面）に、SD のモデルを 1 つ出して回す。開発版だけ。ゲームのスレッドから呼ぶ。
// 渡すのは item_model::Inspect に通ったモデルだけ。ゲームの組み立ては中身を疑わないので、通っていない物は落ちる。
namespace gohan::game::model_preview {
Bounds Measure(const std::uint8_t *data, std::size_t size);

enum class Outcome { Ok, NoRoom, Failed };
bool Wire();
bool Empty(); // 何も持っていない
// Empty の時だけ。stand は載せる台で、台を見せない時は nullptr。姿勢のアニメが無い傘は、Plain として出す。
Outcome Build(const item_model::Model &model, Stage stage, const item_model::Model *stand);
void Step(bool visible, const Spin &spin);     // 毎フレーム。visible の間だけ出す。捨てる物は、描き終わってから返す
bool Showing();                               // 出せる物がある
Stage Shape();                                // 今の物の見せ方
void Drop();                                  // 今の物を捨て始める
void Shutdown();
} // namespace gohan::game::model_preview
