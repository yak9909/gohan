#include "features/map_players/map_players.hpp"
#include "game/map_players.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"
namespace gohan::features::map_players {
namespace {
menu::Result Set(bool on) { return menu::FromGame(game::map_players::Set(on)); }
bool Wire() { game::map_players::Wire(); return true; }
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::GameMapPlayers, menu::Patch{.set = Set, .is_active = game::map_players::Active})};
const core::Feature feature{"map.players", Wire, game::map_players::Shutdown, core::ShutdownStage::Other};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
}
