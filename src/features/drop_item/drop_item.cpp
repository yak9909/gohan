#include "features/drop_item/drop_item.hpp"
#include "game/drop.hpp"
#include "game/feet_item.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <cstdio>

namespace gohan::features::drop_item {
namespace {
constexpr const char *Title = "足元のアイテムを指定";
constexpr auto DropItem = static_cast<menu::u16>(menu::MenuId::ItemsDropItem);
constexpr auto DropFlags = static_cast<menu::u16>(menu::MenuId::ItemsDropFlags);

menu::Result RunPickFeet() {
    std::uint32_t value;
    if (!game::feet_item::Read(value)) {
        menu::PostText(Title, "足元を読み取れません", true);
        return menu::Result::Told;
    }
    if (!game::feet_item::HasItem(value)) {
        menu::PostText(Title, "足元にアイテムがありません", true);
        return menu::Result::Told;
    }
    const auto id = game::feet_item::Id(value);
    const auto flags = game::drop::ItemFlags(value);
    menu::s32 previous_flags;
    if (!menu::ReadSetting(DropFlags, previous_flags) || !menu::WriteSetting(DropFlags, flags)) {
        menu::PostText(Title, "ドロップフラグを変更できません", true);
        return menu::Result::Told;
    }
    if (!menu::WriteSetting(DropItem, id)) {
        menu::WriteSetting(DropFlags, previous_flags);
        menu::PostText(Title, "ドロップアイテムを変更できません", true);
        return menu::Result::Told;
    }
    char text[96];
    std::snprintf(text, sizeof(text), "%04X (フラグ %04X) にしました", unsigned(id), unsigned(flags));
    menu::PostText(Title, text);
    return menu::Result::Told;
}
bool Wire() { return true; }
void Shutdown() {}
const core::Feature feature{"drop_item", Wire, Shutdown, core::ShutdownStage::Other};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::ItemsDropItem, menu::SettingValue{}),
    GOHAN_ITEM(menu::MenuId::ItemsDropPickFeet, menu::Trigger{.run = RunPickFeet}),
};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
}
