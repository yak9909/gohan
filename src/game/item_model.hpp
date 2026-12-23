#pragma once
#include "core/files.hpp"
#include "game/item_model_check.hpp"
#include "game/patch_set.hpp"
#include <vector>

// 手に持つ道具・かぶり物・アクセサリーのモデルを、SD の bcres に替える（開発版だけ）。ゲームのスレッドから呼ぶ。
// ゲームがファイルを読みに行く前に、読み終わった形で中身を渡す。組み立て・取り付け・後始末は全部ゲームが行う。
namespace gohan::game::item_model {
struct Model {
    std::uint16_t id = 0; // アイテムの番号
    core::files::Buffer file;
    Report report;
};
Result Wire();
void Inspect(Model &model); // 調べて report を埋める。LUT を引くので、ゲームのスレッドで
// 今のモデルを全部入れ替える。空にすると止める。次に持ち替え・着替え・場面の移動をした時から効く。
Result Use(std::vector<Model> models);
bool Active();
enum class Trouble { None, NoRoom, WrongKind }; // 置き場が足りない / その道具に要る骨やアニメが無い
bool Take(Trouble &trouble, std::uint16_t &id); // 替えられなかった物を 1 つ取り出す
void Shutdown();
} // namespace gohan::game::item_model
