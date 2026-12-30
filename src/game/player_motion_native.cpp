#include "game/player_motion.hpp"
#include "game/map_collapse.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <iterator>

namespace gohan::game::player_motion {
bool Wire() {
    const CodeCheck checks[] = {
        {generated::LocalIndexEntry_addr, generated::LocalIndexEntry_len, generated::LocalIndexEntry_crc32},
        {generated::LocalActorEntry_addr, generated::LocalActorEntry_len, generated::LocalActorEntry_crc32},
        {generated::WorldCoordsEntry_addr, generated::WorldCoordsEntry_len, generated::WorldCoordsEntry_crc32},
    };
    return VerifyNative(checks);
}
namespace {
// 地図の画面は種類ごとに別のクラスで、同じ「地図の部品」を違う場所に持つ。画面は種類の番号順の欄に入るが、閉じた後の欄が
// 消えるとは限らないので、ゲームと同じく、地図を管理する物が持つ「今の種類」の欄だけを見る。
constexpr std::uintptr_t Screens = generated::vc_MAPBOOL_addr + 4, Manager = generated::vc_MAPBOOL_addr + 0x1C;
constexpr std::uintptr_t MapPart = 0x008E82AC;                   // 部品の仮想表
constexpr unsigned PartAt[] = {2684, 972, 972, 972, 3508, 1812}; // 村・商店街・室内・島・ツアー 2 種
constexpr unsigned KindAt = 64, PaneAt = 45900, RangeAt = 45972, SizeAt = 46036, PartBytes = 46060;
bool ReadMap(MapView &map) {
    const auto manager = *reinterpret_cast<const std::uint32_t *>(Manager);
    if (!manager || !memory::Readable(manager + KindAt, 1)) return false;
    const unsigned kind = *reinterpret_cast<const std::uint8_t *>(manager + KindAt);
    if (kind >= std::size(PartAt)) return false;
    const auto screen = reinterpret_cast<const std::uint32_t *>(Screens)[kind];
    const auto part = screen + PartAt[kind];
    if (!screen || !memory::Readable(part, PartBytes) || *reinterpret_cast<const std::uint32_t *>(part) != MapPart) return false;
    const auto *range = reinterpret_cast<const float *>(part + RangeAt), *size = reinterpret_cast<const float *>(part + SizeAt);
    map = {.tile_w = size[2], .tile_h = size[3], .columns = size[0], .rows = size[1], .offset_x = size[4], .offset_y = size[5],
           .centre_x = range[0], .centre_y = range[1], .half_w = range[2], .half_h = range[3]};
    auto pane = *reinterpret_cast<const std::uint32_t *>(part + PaneAt);
    for (unsigned depth = 0; pane && depth < 8; ++depth) {
        if (!memory::Readable(pane, sizeof(generated::NwLytPane))) return false;
        const auto &node = *reinterpret_cast<const generated::NwLytPane *>(pane);
        map.pane_x += node.translate[0];
        map.pane_y += node.translate[1];
        pane = reinterpret_cast<std::uint32_t>(node.parent);
    }
    return true;
}
} // namespace
bool MapCoordinates(int x, int y, Direction &world) {
    if (map_collapse::TouchReserved()) return false;
    if (!*reinterpret_cast<const generated::vc_MAPBOOL_t *>(generated::vc_MAPBOOL_addr)) return false;
    const unsigned room = *reinterpret_cast<const generated::g_CurrentRoomId_t *>(generated::g_CurrentRoomId_addr);
    MapView map;
    return (room < 2 || (room >= 0x68 && room < 0x80)) && ReadMap(map) && TouchCoordinates(map, x, y, world); // 村・商店街・島・ツアー
}
} // namespace gohan::game::player_motion
