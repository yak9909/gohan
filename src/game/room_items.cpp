#include "game/room_items.hpp"
#include <cstring>

namespace gohan::game::room_items {
namespace {
struct Header {
    char magic[8];
    std::uint16_t version, tabs, kinds, items, per_page, reserved;
    std::uint32_t size;
};
static_assert(sizeof(Header) == 24 && sizeof(Tab) == 8 && sizeof(Kind) == 36 && sizeof(Item) == 4);
constexpr char Magic[8] = {'G', 'O', 'H', 'I', 'T', 'E', 'M', 0};
} // namespace

bool Table::Load(core::files::Buffer &&file) {
    *this = {};
    if (!file || file.size < sizeof(Header)) return false;
    Header head;
    std::memcpy(&head, file.data.get(), sizeof(head));
    const std::size_t size = sizeof(Header) + head.tabs * sizeof(Tab) + head.kinds * sizeof(Kind) + head.items * sizeof(Item);
    if (std::memcmp(head.magic, Magic, sizeof(Magic)) || head.version != 1 || head.per_page != PerPage || !head.tabs ||
        head.size != size || file.size != size)
        return false;
    const auto *tabs = reinterpret_cast<const Tab *>(file.data.get() + sizeof(Header));
    const auto *kinds = reinterpret_cast<const Kind *>(tabs + head.tabs);
    for (unsigned i = 0; i < head.tabs; ++i)
        if (!tabs[i].kind_count || tabs[i].first_kind + tabs[i].kind_count > head.kinds) return false;
    for (unsigned i = 0; i < head.kinds; ++i)
        if (kinds[i].first + kinds[i].count > head.items || !std::memchr(kinds[i].icon, 0, sizeof(kinds[i].icon))) return false;
    tabs_ = tabs;
    kinds_ = kinds;
    items_ = reinterpret_cast<const Item *>(kinds + head.kinds);
    tab_count_ = head.tabs;
    file_ = std::move(file);
    return true;
}
const Tab *Table::Find(Window window, unsigned index) const {
    for (unsigned i = 0; i < tab_count_; ++i)
        if (tabs_[i].window == std::uint8_t(window) && tabs_[i].index == index) return &tabs_[i];
    return nullptr;
}
unsigned Table::Pages(const Tab &tab) const {
    unsigned pages = 0;
    for (const auto &kind : Kinds(tab)) pages += kind.Pages();
    return pages;
}
Place Table::Locate(const Tab &tab, int page) const {
    if (page < 0) return {};
    unsigned rest = unsigned(page);
    const auto kinds = Kinds(tab);
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        if (rest < kinds[i].Pages()) return {int(i), rest};
        rest -= kinds[i].Pages();
    }
    return {};
}
unsigned Table::FirstPage(const Tab &tab, int kind) const {
    unsigned pages = 0;
    const auto kinds = Kinds(tab);
    for (int i = 0; i < kind && i < int(kinds.size()); ++i) pages += kinds[i].Pages();
    return pages;
}
const Item *Table::At(const Tab &tab, int page, unsigned cell) const {
    const auto place = Locate(tab, page);
    if (place.kind < 0 || cell >= PerPage) return nullptr;
    const auto &kind = Kinds(tab)[std::size_t(place.kind)];
    const unsigned index = place.page * PerPage + cell;
    return index < kind.count ? &items_[kind.first + index] : nullptr;
}
} // namespace gohan::game::room_items
