#include "ui/native_panels.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/input/buttons.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include <CTRPluginFramework.hpp>
namespace gohan::ui::native_panels {
namespace {
lists::CatalogList catalog;
GameLabel labels;
MapPanel map;
StylePanel style;
ChoicePanel choices;
#ifdef GOHAN_DEV
TerrainPanel terrain;
bool CleanTerrain() { return terrain.Cleanup(); }
GrassPanel grass;
bool CleanGrass() { return grass.Cleanup(); }
#endif
core::input_block::Owner input_owner;
bool wired = false;
bool CleanCatalog() { return catalog.Cleanup(); }
bool CleanLabels() { return labels.Cleanup(); }
bool CleanLease() { return true; }
bool CleanMap() { return map.Cleanup(); }
bool CleanStyle() { return style.Cleanup(); }
bool CleanChoices() { return choices.Cleanup(); }
void Step() {
    const auto state = bottom_screen_lease::Status();
    auto input = ui::input::Read();
    auto *menu = CTRPluginFramework::PluginMenu::GetRunningInstance();
    const bool blocked = PanelInput().Blocked() || (menu && menu->IsOpen());
    input = PanelInput().Filter(input, blocked);
    unsigned dirs = (input.buttons >> 4) & 15;
    catalog.Step(state, dirs, ui::input::NowMs(), input.touching, input.x, input.y,
                 (input.buttons & ui::input::button::A) != 0, !blocked);
    labels.Step(state);
    map.Step(state);
    style.Step(state);
    choices.Step(state, input);
#ifdef GOHAN_DEV
    terrain.Step(state);
    grass.Step(state);
#endif
    core::input_block::Global().Set(input_owner, {catalog.Drained() && !choices.InUse() ? 0u : core::input_block::group::Everything, 0});
}
void StopFeature() { Shutdown(); }
}
lists::CatalogList &Catalog() { return catalog; }
GameLabel &Labels() { return labels; }
MapPanel &Map() { return map; }
StylePanel &Style() { return style; }
ChoicePanel &Choices() { return choices; }
#ifdef GOHAN_DEV
TerrainPanel &Terrain() { return terrain; }
GrassPanel &Grass() { return grass; }
#endif
bool LeaseOnly(bool shown) {
    if (shown) return bottom_screen_lease::Acquire(4);
    return bottom_screen_lease::Release(4) && bottom_screen_lease::ResourcesReturned(4);
}
bool Wire() {
    if (wired) return true;
    if (!bottom_screen_lease::ConfigureCleanup(0, CleanCatalog) ||
        !bottom_screen_lease::ConfigureCleanup(1, CleanLabels) ||
        !bottom_screen_lease::ConfigureCleanup(2, CleanLease) ||
        !bottom_screen_lease::ConfigureCleanup(3, CleanMap) ||
        !bottom_screen_lease::ConfigureCleanup(6, CleanStyle) ||
        !bottom_screen_lease::ConfigureCleanup(10, CleanChoices)) return false;
#ifdef GOHAN_DEV
    if (!bottom_screen_lease::ConfigureCleanup(8, CleanTerrain) || !bottom_screen_lease::ConfigureCleanup(9, CleanGrass)) return false;
#endif
    if (!game::CatalogContent::Wire()) return false;
    game::ChoiceList::Wire(); // 使えない版では、出す時に断る
#ifdef GOHAN_DEV
    game::Dialog::Wire();
#endif
    if (!bottom_screen_lease::Wire()) { game::CatalogContent::Shutdown(); return false; }
    if (core::input_block::Global().Acquire("native catalog", input_owner) != core::input_block::Result::Ok) {
        bottom_screen_lease::Shutdown(); game::CatalogContent::Shutdown(); return false;
    }
    const auto change = core::frame::Global().Add(Step, 120);
    wired = change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged;
    if (!wired) {
        bottom_screen_lease::Shutdown(); game::CatalogContent::Shutdown();
        core::input_block::Global().Release(input_owner);
    }
    return wired;
}
bool Shutdown() {
    catalog.Stop(); labels.Stop(); map.Stop(); style.Stop(); choices.Stop();
#ifdef GOHAN_DEV
    terrain.Stop();
    grass.Stop();
#endif
    const bool drained = bottom_screen_lease::Shutdown();
#ifdef GOHAN_DEV
    if (!terrain.Drained() || !grass.Drained()) return false;
#endif
    if (!drained || !catalog.Drained() || !labels.Drained() || !map.Drained() || !style.Drained() || !choices.Drained()) return false;
    game::CatalogContent::Shutdown();
    if (wired) {
        const auto removed = core::frame::Global().Remove(Step);
        for (unsigned n = 0; !core::frame::Global().IsApplied(removed.revision); ++n) {
            if (n >= 200) return false;
            game::BottomScreenWait(10);
        }
    }
    core::input_block::Global().Release(input_owner); wired = false; return true;
}
const core::Feature &Feature() {
    static const core::Feature f{"ui.native_panels", Wire, StopFeature, core::ShutdownStage::GameHooks}; return f;
}
}
