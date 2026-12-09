#pragma once
#include "game/town_buildings.hpp"

// 公共事業の操作の結果の文言（開発用の項目とエディターで共用）。
namespace gohan::features::public_works {
inline const char *ResultText(game::town::Result r) {
    using R = game::town::Result;
    switch (r) {
    case R::Ok: return "完了";
    case R::NotInVillage: return "村の屋外ではありません";
    case R::NoSaveData: return "建物表が読めません";
    case R::NoPlayer: return "プレイヤーが取れません";
    case R::InvalidId: return "その番号の建物はありません";
    case R::NoFreeSlot: return "建物の空きがありません";
    case R::NoSelection: return "建物を選んでいません";
    case R::EmptySlot: return "選んだスロットに建物がありません";
    case R::NoFreeStand: return "マイデザインの看板の空きがありません";
    case R::TooManyKinds: return "公共事業の種類が多すぎます（ゲームが読み込める上限）";
    case R::NoHeapRoom: return "建物用の空きメモリが足りません。";
    case R::MapLimit: return "地図のアイコンがゲームで作れる上限を超えます";
    case R::Busy: return "前の処理が終わっていません";
    }
    return "?";
}
inline const char *WhyText(game::town::ReloadWhy why) {
    using W = game::town::ReloadWhy;
    switch (why) {
    case W::None: return "-";
    case W::NoManager: return "建物の管理役が取れない";
    case W::Special: return "その場で作れない特殊な建物";
    case W::SharedPoolFull: return "共有の資源枠に空きがない";
    case W::ParentHeapLow: return "建物用の親ヒープの空きが少ない";
    case W::SpawnFailed: return "生成に失敗";
    case W::ActorNotFound: return "消す実体が見つからない";
    }
    return "?";
}
} // namespace gohan::features::public_works
