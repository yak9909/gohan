#include "features/town/grass_type.hpp"
#include "game/town_grass_type.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::town::grass_type {
namespace {
menu::Result Write(menu::s32 choice) { return menu::FromGame(game::town_grass_type::Write(choice)); }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::TownGrassType, menu::GameValue{.read = game::town_grass_type::Read, .write = Write}),
};
const core::Feature feature{"town.grass_type", game::town_grass_type::Wire, game::town_grass_type::Shutdown, core::ShutdownStage::Other};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::town::grass_type
