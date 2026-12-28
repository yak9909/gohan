#include "features/map_collapse/map_collapse.hpp"
#include "game/map_collapse.hpp"
#include "game/hook_batch.hpp"
#include "core/frame.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"
#include "menu_ids.hpp"
namespace gohan::features::map_collapse {
namespace {
namespace native=game::map_collapse;
void Step(){const auto lease=ui::bottom_screen_lease::Status();native::Refresh(lease.restored && !lease.requested && !lease.stopping && !ui::native_panels::PanelInput().Blocked());}
menu::Result Set(bool on){return native::SetEnabled(on)?menu::Result::Ok:menu::Result::Unsupported;}
bool Wire(){
    if(!native::Wire())return true; // 対象外の版でも他機能を準備する。
    const auto r=core::frame::Global().Add(Step,47).result;
    if(r==core::frame::Result::Queued || r==core::frame::Result::Unchanged)return true;
    native::Shutdown();return false;
}
void Shutdown(){game::PausedGame pause;core::frame::Global().Remove(Step);native::Shutdown();}
const menu::Bound bindings[]={GOHAN_ITEM(menu::MenuId::GameMapCollapse,menu::Patch{.set=Set,.is_active=native::Active})};
const core::Feature feature{"map_collapse",Wire,Shutdown,core::ShutdownStage::GameHooks};
}
const core::Feature &Feature(){return feature;}
std::span<const menu::Bound> Bindings(){return bindings;}
}
