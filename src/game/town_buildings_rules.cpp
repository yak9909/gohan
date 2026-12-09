#include "game/town_buildings.hpp"
#include <array>

namespace gohan::game::town::rules {
namespace {
// 建物 id ごとの下画面の地図のアイコンの枠。ゲームの割り当て関数（MapBase_AllocBuildingIcon）を全 id で
// 動かして得た表。'A' = 割り当て枠 10 個、'B' = 割り当て枠 8 個、'F' = 固定の枠、'-' = アイコン無し。
constexpr char MapPools[EmptyId + 1] =
    "FFFF----FFFFFFFFFF--------------"
    "--------------------------------"
    "--FFFFFFFFFFAAA-AAAAAAAAAAB-B-AA"
    "A--------A----------------------"
    "-----AA--A--A---BBBBBBBBBBBBBBBB"
    "BBBBBBBB------------------------"
    "------A-------------------------"
    "----------------------------";
static_assert(sizeof(MapPools) == EmptyId + 1);
// 共有の 64 枠を使う実体のプロファイル（実体の仮想表の同じ欄が共有の資源の枠から借りる 7 種）。
constexpr std::array<std::uint32_t, 7> SharedPoolProfiles = {0x80, 0x8D, 0x8E, 0x8F, 0x90, 0x92, 0x93};
} // namespace

bool IsBuilding(std::uint16_t id) { return id < EmptyId; }
bool IsDesignStand(std::uint16_t id) { return id == 0xDC || id == 0xDD; }
bool IsSpecial(std::uint16_t id) { return (id >= 80 && id <= 83) || id == 89 || id == 90 || id == 93; }
char MapPool(std::uint16_t id) { return id < EmptyId ? MapPools[id] : '-'; }

void CountMapPools(std::span<const Slot> slots, unsigned &a, unsigned &b) {
    a = b = 0;
    for (const auto &s : slots) {
        // 地図はマス x が 16 以上の物だけを置く（ゲームの置き直しと同じ）。
        if (!IsBuilding(s.id) || s.x < 16) continue;
        const char pool = MapPool(s.id);
        a += pool == 'A';
        b += pool == 'B';
    }
}

bool MapWouldCrash(unsigned a, unsigned b) {
    // A は 10 を超えると B を上書きする（星のアイコン。ゲーム自身の読み直しでも起きて落ちない）。
    // A が 18、または B が工事中の 1 つを足して 8 を超えると、初期化されていないアイコンに届いて落ちる。
    return a > MapCrashA || b + MapPendingReserve > MapPoolB;
}

bool UsesSharedPool(std::uint32_t profile) {
    for (auto p : SharedPoolProfiles)
        if (p == profile) return true;
    return false;
}

unsigned SharedKinds(std::span<const Slot> slots, std::uint16_t extra, std::uint32_t (*profile)(std::uint16_t)) {
    bool seen[EmptyId] = {};
    unsigned kinds = 0;
    auto count = [&](std::uint16_t id) {
        if (!IsBuilding(id) || seen[id] || !UsesSharedPool(profile(id))) return;
        seen[id] = true;
        ++kinds;
    };
    for (const auto &s : slots) count(s.id);
    count(extra);
    return kinds;
}

int NearestTo(std::span<const Slot> slots, unsigned x, unsigned y) {
    int best = -1;
    unsigned best_distance = ~0u;
    for (unsigned i = 0; i < slots.size(); ++i) {
        if (!IsBuilding(slots[i].id)) continue;
        const int dx = int(slots[i].x) - int(x), dy = int(slots[i].y) - int(y);
        const unsigned d = unsigned(dx * dx + dy * dy);
        if (d < best_distance) { best_distance = d; best = int(i); }
    }
    return best;
}

bool HasFreeSlot(std::span<const Slot> slots) {
    for (const auto &s : slots)
        if (!IsBuilding(s.id)) return true;
    return false;
}
} // namespace gohan::game::town::rules
