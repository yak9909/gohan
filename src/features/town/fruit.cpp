#include "features/town/fruit.hpp"
#include "game/town_fruit.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::town::fruit {
namespace {
menu::Result Write(menu::s32 choice) { return menu::FromGame(game::town_fruit::Write(choice)); }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::TownFruit, menu::GameValue{.read = game::town_fruit::Read, .write = Write}),
};
const core::Feature feature{"town.fruit", game::town_fruit::Wire, game::town_fruit::Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::town::fruit
