#include "game/terrain_assets.hpp"
#ifdef GOHAN_DEV
#include "game/darc.hpp"
#include "game/romfs_pictures.hpp"
#include "game/terrain.hpp"
#include "terrain_layout.hpp"
#include <algorithm>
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
        romfs::Window window(r);
        for (std::size_t n = 0; n < assets.names.size(); ++n) {
            if (!window.Read(n * BlockBytes, block.get(), BlockBytes)) return romfs::Failure::Read;
            assets.shapes[n] = Describe(block.get(), assets.names[n].c_str());
        }
        return romfs::Failure::None;
    }, &a);
    if (!ground.ready) { a.failure = "地形のデータを読めませんでした"; return; }
    if (!ModelBytes(a.names, a.bytes)) { a.failure = "地形のモデルの大きさを調べられませんでした"; return; }
    for (std::size_t n = 0; n < a.names.size(); ++n) if (!a.bytes[n]) a.shapes[n].town = false; // 大きさが分からない物は出さない
    darc::Writer out;
    for (const auto &image : layout::Images) out.Add(image.name, {image.data, image.data + image.bytes});
    const auto take = [&](const char *arc, const std::vector<std::string> &names) {
        return romfs::TakePictures(session, arc, names, PictureLimit, out);
    };
    for (const auto &source : Sources) {
        std::vector<std::string> names;
        for (const char *name : source.names) if (name) names.push_back(name);
        if (!take(source.arc, names)) { a.failure = "画面の部品を読めませんでした"; return; }
    }
    std::vector<std::string> pictures{"tc_mpi_A_00.bclim", "tc_mpi_B_00.bclim"};
    for (std::uint16_t n = 0; n < a.names.size(); ++n) if (a.shapes[n].town && !Own(n)) pictures.push_back(a.names[n] + ".bclim");
    if (!take(MapArc, pictures)) { a.failure = "区画の絵を読めませんでした"; return; }
    a.archive = out.Build();
}
} // namespace gohan::game::terrain
#endif
