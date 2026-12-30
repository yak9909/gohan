#include "game/grass_assets.hpp"
#ifdef GOHAN_DEV
#include "game/darc.hpp"
#include "game/grass_town.hpp"
#include "game/romfs_pictures.hpp"
#include "game/terrain_acres.hpp"
#include "grass_layout.hpp"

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
constexpr std::uint32_t PictureLimit = 0x8000;

bool Town(romfs::Session &session, const Assets &a, std::vector<std::uint8_t> &town) {
    town.assign(std::size_t(TownSide * TownSide), 0xFF);
    return terrain::EachAcre(session, a.map, a.names, [&](int column, int row, const Picture &p) { return PutAcre(town, column, row, p); });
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
    if (!darc::Find(a.archive, "town.bin", ground) || !darc::Find(a.archive, "cells.bin", cells) || !darc::Find(a.archive, "brush.bin", brush)) { a.failure = "画面の部品を作れませんでした"; return; }
    a.town = ground.offset;
    a.cells = cells.offset;
    a.brush = brush.offset;
}
} // namespace gohan::game::grass
#endif
