#pragma once
#include "core/feature.hpp"
#include "ui/lists/catalog_list.hpp"
#include "ui/game_label.hpp"
#include "ui/map_panel.hpp"
namespace gohan::ui::native_panels {
lists::CatalogList &Catalog();
GameLabel &Labels();
MapPanel &Map();
bool LeaseOnly(bool shown);
bool Wire();
bool Shutdown();
const core::Feature &Feature();
}
