#include "game/terrain_assets.hpp"
#ifdef GOHAN_DEV
#include "game/darc.hpp"
#include "game/romfs.hpp"
#include "terrain_layout.hpp"
#include <cstdio>
#include <memory>

namespace gohan::game::terrain {
namespace {
struct Source { const char *arc, *names[4]; };
constexpr Source Sources[] = {
    {"Layout/Menu/mvmnt_undscrn.arc", {"my_mvm_check.bclim"}},
    {"Layout/Menu/menu_tab.arc", {"my_men_tab_00.bclim"}},
    {"Layout/chip/chip.arc", {"my_cmn_BaseStripeL8_01.bclim"}},
    {"Layout/Cursor/crsl_hand.arc", {"tc_crsl_hand_c.bclim"}},
    {"Layout/catalog/catalogue.arc", {"ny_pct_leaf.bclim"}},
};
constexpr const char *MapArc = "Layout/Menu/map_village.arc", *GroundFile = "Bg/Data/grd_jmp.bin";
constexpr std::uint32_t PictureLimit = 0x8000;

struct Take { // 1 つの資源から、欲しい名前の絵を全部写す
    const std::vector<std::string> *wanted;
    darc::Writer *out;
    const char *missing = nullptr;
};
romfs::Failure TakePictures(const romfs::Reader &r, void *context) {
    auto &take = *static_cast<Take *>(context);
    std::uint8_t head[28];
    if (!r.Read(0, head, sizeof(head))) return romfs::Failure::Read;
    const auto at = darc::Table(head, r.size);
    if (!at.bytes) return romfs::Failure::Darc;
    std::vector<std::uint8_t> table(at.bytes);
    if (!r.Read(at.offset, table.data(), table.size())) return romfs::Failure::Read;
    for (const auto &name : *take.wanted) {
        darc::Entry e;
        if (!darc::Find(table, name, r.size, e) || e.bytes > PictureLimit) { take.missing = name.c_str(); return romfs::Failure::Darc; }
        std::vector<std::uint8_t> data(e.bytes);
        if (!r.Read(e.offset, data.data(), data.size())) return romfs::Failure::Read;
        take.out->Add(name, std::move(data));
    }
    return romfs::Failure::None;
}
bool Own(std::uint16_t number) {
    char name[16];
    std::snprintf(name, sizeof(name), "own_%02X.bclim", unsigned(number));
    for (const auto &image : layout::Images) if (!std::strcmp(image.name, name)) return true;
    return false;
}
} // namespace

std::string PictureOf(const Assets &assets, std::uint16_t number) {
    if (Own(number)) {
        char name[16];
        std::snprintf(name, sizeof(name), "own_%02X.bclim", unsigned(number));
        return name;
    }
    return number < assets.shapes.size() && assets.shapes[number].town ? assets.names[number] + ".bclim" : "own_9A.bclim";
}
void Load(Assets &a) {
    romfs::Session session;
    a.shapes.assign(a.names.size(), {});
    a.bytes.assign(a.names.size(), 0);
    const auto ground = session.Visit(GroundFile, [](const romfs::Reader &r, void *context) {
        auto &assets = *static_cast<Assets *>(context);
        const auto block = std::make_unique<std::uint8_t[]>(BlockBytes);
        for (std::size_t n = 0; n < assets.names.size(); ++n) {
            if (!r.Read(n * BlockBytes, block.get(), BlockBytes)) return romfs::Failure::Read;
            assets.shapes[n] = Describe(block.get(), assets.names[n].c_str());
        }
        return romfs::Failure::None;
    }, &a);
    if (!ground.ready) { a.failure = "地形のデータを読めませんでした"; return; }
    for (std::size_t n = 0; n < a.names.size(); ++n) {
        if (!a.shapes[n].town) continue;
        const auto path = "Bg/Outdoor/Models/" + a.names[n] + ".bcres";
        session.Visit(path.c_str(), [](const romfs::Reader &r, void *out) {
            *static_cast<std::uint32_t *>(out) = std::uint32_t(r.size);
            return romfs::Failure::None;
        }, &a.bytes[n]);
        if (!a.bytes[n]) a.shapes[n].town = false; // 大きさが分からない物は出さない
    }
    darc::Writer out;
    for (const auto &image : layout::Images) out.Add(image.name, {image.data, image.data + image.bytes});
    const auto take = [&](const char *arc, const std::vector<std::string> &names) {
        Take t{&names, &out};
        return session.Visit(arc, TakePictures, &t).ready && !t.missing;
    };
    for (const auto &source : Sources) {
        std::vector<std::string> names;
        for (const char *name : source.names) if (name) names.push_back(name);
        if (!take(source.arc, names)) { a.failure = "画面の部品を読めませんでした"; return; }
    }
    std::vector<std::string> pictures{"tc_mpi_A_00.bclim"};
    for (std::uint16_t n = 0; n < a.names.size(); ++n) if (a.shapes[n].town && !Own(n)) pictures.push_back(a.names[n] + ".bclim");
    if (!take(MapArc, pictures)) { a.failure = "区画の絵を読めませんでした"; return; }
    a.archive = out.Build();
}
} // namespace gohan::game::terrain
#endif
