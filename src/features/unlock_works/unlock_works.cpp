#include "features/unlock_works/unlock_works.hpp"
#include "game/unlock_works.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::unlock_works {
namespace {
menu::Result Run() { return menu::FromGame(game::unlock_works::UnlockAll()); }
bool Wire() {
    game::unlock_works::Wire();
    return true; // 版が違う時はこの項目だけ断る。
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::TownUnlockWorks, menu::Trigger{.run = Run})};
const core::Feature feature{"town.unlock_works", Wire, game::unlock_works::Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::unlock_works
