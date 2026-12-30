#include "game/map_assets.hpp"
#include "game/darc.hpp"
#include "game/hidden_icon_archive.hpp"
#include "game/map_board.hpp"
#include "game/map_icons.hpp"
#include "game/romfs_pictures.hpp"
#include "game/terrain_acres.hpp"
#include "map_layout.hpp"

namespace gohan::game::map {
namespace {
struct Source { const char *arc, *names[5]; };
constexpr Source Sources[] = {
    {"Layout/Menu/mvmnt_undscrn.arc", {"my_mvm_check.bclim"}},
    {"Layout/Menu/map_village.arc", {"tc_mpi_A_00.bclim", "tc_mpi_B_00.bclim"}},
    {"Layout/Edit/edit.arc", {"my_edt_btn_00.bclim", "my_edt_Ipen_01.bclim", "my_pct_zoomD.bclim", "my_pct_zoomU.bclim"}},
    {"Layout/Swkbd/swkbd_qwerty.arc", {"KtpQweKey00.bclim", "KtpQweKey00on.bclim"}},
    {"Layout/common/cmn_btn.arc", {"my_cbn_btn.bclim"}},
    {"Layout/ItemWin/item_scrn.arc", {"im_cmn_toge_00.bclim", "my_cmn_itm_hole.bclim", "my_cmn_slct_item.bclim"}},
    {"Layout/chip/chip.arc", {"my_min_GroupP_00.bclim", "my_min_GroupW_00.bclim"}},
};
constexpr const char *ChipArc = "Layout/chip/chip.arc", *Group = "cip_group_00.bclyt", *Round = "my_cip_01C_02x02.bclim", *Square = "my_cip_01P_02x02.bclim";
constexpr std::uint32_t PictureLimit = 0x8000;
constexpr int HouseOpacity = 200;

bool Chips(romfs::Session &session, Assets &a) {
    darc::Writer taken;
    if (!romfs::TakePictures(session, ChipArc, {Group, Round, Square}, PictureLimit, taken)) return false;
    const auto files = taken.Build();
    const auto file = [&](const char *name, std::span<const std::uint8_t> &out) {
        darc::Entry e;
        if (!darc::Find(files, name, e)) return false;
        out = std::span(files).subspan(e.offset, e.bytes);
        return true;
    };
    std::span<const std::uint8_t> group, round, square;
    grass::Picture item, house;
    if (!file(Group, group) || !file(Round, round) || !file(Square, square) || !grass::Parse(round, item) || !grass::Parse(square, house)) return false;
    a.group.assign(group.begin(), group.end());
    for (unsigned k = 0; k < Kinds; ++k)
        if (!DecodeChip(k == Building ? house : item, ChipColours[k].dark, ChipColours[k].light, k == Building ? HouseOpacity : 255, a.chips[k])) return false;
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
    if (!Chips(session, a)) { a.failure = "コマの絵を読めませんでした"; return; }
    if (!terrain::EachAcre(session, a.map, a.names, [&](int column, int row, const grass::Picture &p) { return a.town.PutAcre(column, row, p); })) {
        a.failure = "区画の絵を読めませんでした";
        return;
    }
    a.town.Finish();
    char path[96];
    if (core::files::CommonPath(path, sizeof(path), "hidden_item_icons.arc")) a.hidden = core::files::ReadAll(path, items::HiddenIconArchive::Limit);
    // ゲームは .bclim を全部 VRAM へ写すので、直接貼る物は別の名前にする。
    constexpr const char *Pictures[] = {"map0.bin", "map1.bin"};
    for (const char *name : Pictures) out.Add(name, std::vector<std::uint8_t>(std::size_t(Side * Side * 2)));
    out.Add("icons.bin", std::vector<std::uint8_t>(std::size_t(Board::IconPlaces) * IconBytes));
    a.archive = out.Build();
    darc::Entry e;
    for (int i = 0; i < 2; ++i) {
        if (!darc::Find(a.archive, Pictures[i], e)) { a.failure = "画面の部品を作れませんでした"; return; }
        a.picture[i] = e.offset;
    }
    if (!darc::Find(a.archive, "icons.bin", e)) { a.failure = "画面の部品を作れませんでした"; return; }
    a.icons = e.offset;
}
} // namespace gohan::game::map
