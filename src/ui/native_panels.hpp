#pragma once
#include "core/feature.hpp"
#include "ui/lists/catalog_list.hpp"
#include "ui/choice_panel.hpp"
#include "ui/game_label.hpp"
#include "ui/map_panel.hpp"
#include "ui/style_panel.hpp"
#ifdef GOHAN_DEV
#include "ui/grass_panel.hpp"
#include "ui/terrain_panel.hpp"
#endif
namespace gohan::ui::native_panels {
lists::CatalogList &Catalog();
GameLabel &Labels();
MapPanel &Map();
StylePanel &Style();
ChoicePanel &Choices();
#ifdef GOHAN_DEV
TerrainPanel &Terrain();
GrassPanel &Grass();
#endif
bool LeaseOnly(bool shown);
bool Wire();
bool Shutdown();
const core::Feature &Feature();
}
