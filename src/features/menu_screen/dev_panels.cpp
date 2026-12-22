#include "features/menu_screen/dev_panels.hpp"
#ifdef GOHAN_DEV
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include "ui/renderer/renderer.hpp"
#include "features/menu_screen/menu_screen.hpp"
#include <string>

namespace gohan::features::menu_screen::dev_panels {
namespace {
bool shown = false; // 開発用の一覧を出している（決定はこの間だけ受け取る）
std::uint32_t shown_list = 0;
void Yield() { if (shown && ui::native_panels::Catalog().Generation() != shown_list) shown = false; } // ほかの機能が差し替えた
menu::Result ToggleCatalog() {
    Yield();
    if (shown) ui::native_panels::Catalog().Close();
    else {
        std::vector<ui::lists::Row> rows;
        for (unsigned i = 0; i < 40; ++i)
            rows.push_back({"試しの行 " + std::to_string(i), 0, std::to_string(i), " 番"});
        if (!ui::native_panels::Catalog().Show(std::move(rows))) return menu::Result::Busy;
        shown_list = ui::native_panels::Catalog().Generation();
    }
    shown = !shown;
    return menu::Result::Ok;
}
menu::Result ToggleLabels() {
    static bool shown = false;
    std::vector<ui::LabelLine> lines;
    if (!shown) lines = {{"上画面の箱", 0}, {"二段目の試し", 1}};
    if (!ui::native_panels::Labels().Declare(0, std::move(lines))) return menu::Result::Busy;
    shown = !shown;
    return menu::Result::Ok;
}
menu::Result ToggleLease() {
    static bool shown = false;
    if (!ui::native_panels::LeaseOnly(!shown)) return menu::Result::Busy;
    shown = !shown;
    return menu::Result::Ok;
}

menu::Result OpenDesktop() {
    RequestDesktopForDev();
    menu::PostText("デスクトップ", "一覧を閉じるとデスクトップを開きます");
    return menu::Result::Ok;
}

const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevCatalog, menu::Trigger{.run = ToggleCatalog}),
    GOHAN_ITEM(menu::MenuId::DevLabels, menu::Trigger{.run = ToggleLabels}),
    GOHAN_ITEM(menu::MenuId::DevLease, menu::Trigger{.run = ToggleLease}),
    GOHAN_ITEM(menu::MenuId::DevDesktop, menu::Trigger{.run = OpenDesktop}),
};
} // namespace
void PollCatalogDecision() {
    // 一覧はほかの機能（公共事業・チャットコマンド）も使う。自分が出している間だけ決定を取る。
    Yield();
    if (!shown) return;
    const int n = ui::native_panels::Catalog().TakeDecision();
    if (n >= 0) menu::PostText("選んだ行", std::to_string(n).c_str());
}

std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::menu_screen::dev_panels
#endif
