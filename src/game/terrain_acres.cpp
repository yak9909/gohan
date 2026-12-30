#include "game/terrain_acres.hpp"
#include "game/darc.hpp"
#include "game/romfs_pictures.hpp"
#include "terrain_layout.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace gohan::game::terrain {
namespace {
// 外周の区画は、ゲームの地図に絵が無い。地形エディターの自作の絵を使う。
const layout::Own *Own(std::uint16_t number) {
    char name[16];
    std::snprintf(name, sizeof(name), "own_%02X.bclim", unsigned(number));
    for (const auto &image : layout::Images) if (!std::strcmp(image.name, name)) return &image;
    return nullptr;
}
} // namespace
bool EachAcre(romfs::Session &session, const Map &map, const std::array<std::string, Cells> &names, const std::function<bool(int, int, const grass::Picture &)> &put) {
    constexpr std::uint32_t Limit = 0x8000;
    std::vector<std::string> wanted;
    for (unsigned i = 0; i < Cells; ++i) {
        const auto name = names[i] + ".bclim";
        if (!Own(map[i]) && std::find(wanted.begin(), wanted.end(), name) == wanted.end()) wanted.push_back(name);
    }
    darc::Writer taken;
    if (!romfs::TakePictures(session, "Layout/Menu/map_village.arc", wanted, Limit, taken)) return false;
    const auto pictures = taken.Build();
    for (unsigned i = 0; i < Cells; ++i) {
        std::span<const std::uint8_t> file;
        if (const auto *own = Own(map[i])) file = {own->data, own->bytes};
        else if (darc::Entry e; darc::Find(pictures, (names[i] + ".bclim").c_str(), e)) file = std::span(pictures).subspan(e.offset, e.bytes);
        grass::Picture p;
        if (!grass::Parse(file, p) || !put(int(i % Width), int(i / Width), p)) return false;
    }
    return true;
}
} // namespace gohan::game::terrain
