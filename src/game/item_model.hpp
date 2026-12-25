#pragma once
#include "core/files.hpp"
#include "game/item_model_check.hpp"
#include "game/patch_set.hpp"
#include <vector>

// 手に持つ道具・かぶり物・アクセサリーのモデルを、SD の bcres に替える（開発版だけ）。ゲームのスレッドから呼ぶ。
// ゲームがファイルを読みに行く前に、読み終わった形で中身を渡す。組み立て・取り付け・後始末は全部ゲームが行う。
namespace gohan::game::item_model {
struct Model {
    std::uint16_t id = 0;           // 頼まれたアイテムの番号
    std::vector<std::uint16_t> ids; // 同じモデルを使う番号の全部（id も含む）。どれを持っても替わる
    core::files::Buffer file;
    Report report;
};
Result Wire();
void Inspect(Model &model); // 無いメッシュの項目を付け替えてから、調べて report を埋める。LUT を引くので、ゲームのスレッドで
// モデルを替えられるアイテムか（道具・かぶり物・アクセサリーで、マイデザインでない物）。
bool Supports(std::uint16_t id);
// 調べ終わったモデルが、このアイテムに使えるか。道具は、種類によって要る骨やアニメがある。
bool Fits(const Model &model, std::uint16_t id);
// ゲームのカタログで、このアイテムの見本をどう見せるか。
model_preview::Stage StageOf(std::uint16_t id);
// ゲームが同じファイルのモデルを使うアイテムの番号。スコップなどは 1 つのモデルに番号が 2 つある。
std::vector<std::uint16_t> SameModel(std::uint16_t id);
// ゲームの中の、モデルのファイルの名前（scoop・axe など。フォルダと拡張子は無い）。英数字と _ だけ。無ければ ""。
const char *ModelName(std::uint16_t id);
// 今のモデルを全部入れ替える。空にすると止める。次に持ち替え・着替え・場面の移動をした時から効く。
Result Use(std::vector<Model> models);
bool Active();
enum class Trouble { None, NoRoom, WrongKind }; // 置き場が足りない / その道具に要る骨やアニメが無い
bool Take(Trouble &trouble, std::uint16_t &id); // 替えられなかった物を 1 つ取り出す
void Shutdown();
// 資源の頂点の置き場所が決まる前（まだ読んだままの中身の時）に呼ぶ物。同じ関数にフックは 1 本しかかけられないので、ここから渡す。
void SetPlaced(void (*before)(std::uintptr_t holder));

// 資源の入れ物に、中身を「読み終わった」形で渡す。heap から size を借り、入れ物の片付けがそこへ返す。戻り値は置いた番地（0 = 借りられない）。
std::uintptr_t Fill(std::uintptr_t holder, std::uintptr_t heap, const core::files::Buffer &file);
} // namespace gohan::game::item_model
