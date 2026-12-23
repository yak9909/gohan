#include "features/ground_place/ground_place.hpp"
#include "game/ground_place.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::ground_place {
namespace {
menu::Result Set(bool on) { return menu::FromGame(game::ground_place::Set(on)); }
const core::Feature feature{"ground_place", game::ground_place::Wire, game::ground_place::Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::ItemsPlaceAny, menu::Patch{.set = Set, .is_active = game::ground_place::IsActive})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::ground_place
