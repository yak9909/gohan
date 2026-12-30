#include "features/badge/badge.hpp"
#include "game/badge.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::badge {
namespace {
menu::Result Set(bool on) { return menu::FromGame(game::badge::Set(on)); }
bool Active() { return game::badge::IsApplied(); }
bool Wire() {
    game::badge::Wire();
    return true; // 対象外でも他機能の準備を止めない。
}
void Shutdown() { game::badge::Shutdown(); }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::GameBadge, menu::Patch{.set = Set, .is_active = Active}),
};
const core::Feature feature{"badge", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::badge
