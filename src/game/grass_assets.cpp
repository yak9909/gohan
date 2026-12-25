#include "game/grass_assets.hpp"
#ifdef GOHAN_DEV
#include "game/darc.hpp"
#include "game/grass_town.hpp"
#include "game/romfs_pictures.hpp"
#include "grass_layout.hpp"
#include "terrain_layout.hpp"
#include <algorithm>
#include <cstdio>

namespace gohan::game::grass {
namespace {
struct Source { const char *arc, *names[5]; };
constexpr Source Sources[] = {
    {"Layout/Menu/mvmnt_undscrn.arc", {"my_mvm_check.bclim"}},
    {"Layout/Menu/map_village.arc", {"tc_mpi_A_00.bclim", "tc_mpi_B_00.bclim"}},
    {"Layout/Edit/edit.arc", {"my_edt_btn_00.bclim", "my_edt_undo.bclim", "my_edt_Ipen_01.bclim", "my_pct_zoomD.bclim", "my_pct_zoomU.bclim"}},
    {"Layout/Swkbd/swkbd_qwerty.arc", {"KtpQweKey00.bclim", "KtpQweKey00on.bclim"}},
    {"Layout/common/cmn_btn.arc", {"my_cbn_btn.bclim"}},
};
constexpr const char *MapArc = "Layout/Menu/map_village.arc";
constexpr std::uint32_t PictureLimit = 0x8000;

bool Find(const std::vector<std::uint8_t> &archive, const char *name, darc::Entry &out) {
    std::uint8_t head[28];
    if (archive.size() < sizeof(head)) return false;
    std::memcpy(head, archive.data(), sizeof(head));
    const auto at = darc::Table(head, archive.size());
    return at.bytes && darc::Find({archive.begin() + at.offset, archive.begin() + at.offset + at.bytes}, name, archive.size(), out);
}
// 外周の区画は、ゲームの地図に絵が無い。地形エディターの自作の絵を使う。
const terrain::layout::Own *Own(std::uint16_t number) {
    char name[16];
    std::snprintf(name, sizeof(name), "own_%02X.bclim", unsigned(number));
    for (const auto &image : terrain::layout::Images) if (!std::strcmp(image.name, name)) return &image;
    return nullptr;
}
bool Town(romfs::Session &session, const Assets &a, std::vector<std::uint8_t> &town) {
    std::vector<std::string> names;
    for (unsigned i = 0; i < terrain::Cells; ++i) {
        const auto name = a.names[i] + ".bclim";
        if (!Own(a.map[i]) && std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
    }
    darc::Writer taken;
    if (!romfs::TakePictures(session, MapArc, names, PictureLimit, taken)) return false;
    const auto pictures = taken.Build();
    town.assign(std::size_t(TownSide * TownSide), 0xFF);
    for (unsigned i = 0; i < terrain::Cells; ++i) {
        std::span<const std::uint8_t> file;
        if (const auto *own = Own(a.map[i])) file = {own->data, own->bytes};
        else if (darc::Entry e; Find(pictures, (a.names[i] + ".bclim").c_str(), e)) file = std::span(pictures).subspan(e.offset, e.bytes);
        Picture p;
        if (!Parse(file, p) || !PutAcre(town, int(i % terrain::Width), int(i / terrain::Width), p)) return false;
    }
    return true;
}
} // namespace

void Load(Assets &a) {
    romfs::Session session;
    darc::Writer out;
    for (const auto &image : layout::Images) out.Add(image.name, {image.data, image.data + image.bytes});
    for (const auto &source : Sources) {
        std::vector<std::string> names;
        for (const char *name : source.names) if (name) names.push_back(name);
        if (!romfs::TakePictures(session, source.arc, names, PictureLimit, out)) { a.failure = "画面の部品を読めませんでした"; return; }
    }
    std::vector<std::uint8_t> town;
    if (!Town(session, a, town)) { a.failure = "区画の絵を読めませんでした"; return; }
    // ゲームは .bclim を全部 VRAM へ写すので、直接貼る物は別の名前にする。
    out.Add("town.bin", std::move(town));
    out.Add("cells.bin", std::vector<std::uint8_t>(Bytes));
    out.Add("brush.bin", std::vector<std::uint8_t>(layout::Brush * layout::Brush * 2));
    a.archive = out.Build();
    darc::Entry ground, cells, brush;
    if (!Find(a.archive, "town.bin", ground) || !Find(a.archive, "cells.bin", cells) || !Find(a.archive, "brush.bin", brush)) { a.failure = "画面の部品を作れませんでした"; return; }
    a.town = ground.offset;
    a.cells = cells.offset;
    a.brush = brush.offset;
}
} // namespace gohan::game::grass
#endif
