#include "game/terrain_actors.hpp"
#ifdef GOHAN_DEV
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/town_buildings.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace gohan::game::terrain::actors {
namespace {
using Address = std::uintptr_t;
template <class T> T &At(Address base, Address offset = 0) { return *reinterpret_cast<T *>(base + offset); }
constexpr Address ToDrum = 0x0052CE30; // (行列, 位置, 向き) 位置を、丸い地面の上の行列にする
constexpr CodeCheck Checks[] = {{ToDrum, 32, 0x485ABE95}};
// 動いている物の表（基本の管理役の先頭）。
constexpr unsigned ProcessSlots = 0x400, ProcessStride = 20;
constexpr unsigned Profile = 0x0C, Destroying = 0x0F, Type = 0x12, TypeActor = 2, Position = 0x14;
constexpr std::uint16_t ProfilePlayer = 0x69; // プレイヤーは、立てるマスを選んで別に動かす
constexpr unsigned HeightCopies[] = {0x18, 0x24, 0x6C}; // 位置・前の位置・目印の高さ
constexpr unsigned ActorBytes = 0x74;
// 画面に入るかを見る箱（最小 xyz・最大 xyz）と、丸い影への番地が入っている所。種類ごとに違うので、中身で確かめてから使う。
constexpr unsigned Boxes[] = {168, 228, 516, 524, 784, 788, 820, 824, 836, 920, 1048, 1056, 1072, 1080, 1116, 1132, 1148, 1448, 1740, 3052, 3056};
constexpr unsigned Shadows[] = {192, 252, 844, 848, 860, 864, 1080, 1224, 1464, 1484, 1488, 1884, 3076, 3088, 3092};
constexpr Address ShadowsBegin = 0x00A80000, ShadowsEnd = 0x00ABB854;
constexpr unsigned ShadowBytes = 140, ShadowX = 12, ShadowY = 28, ShadowZ = 44;
constexpr float Tile = 32, Near = 256;
constexpr int WithBuilding = 4; // 建物の基点からこのマス数までの物は、建物と同じだけ動かす
// 橋などの、地面に落ちる影の命令。作った時の高さで焼いてあるので、動いた物の分は出さない。
constexpr unsigned BridgeList = 0x67CC, CommandCount = 100;

struct Point { float x, y, z; };
struct Moved { Address actor; Point stood, base; float ground; };
std::vector<Moved> moved;
bool ready = false;

float Ground(const Point &at) { return reinterpret_cast<float (*)(const Point *, unsigned)>(generated::Field_GetGroundHeightAtWorld_addr)(&at, 0); }
Point Drum(const Point &at) {
    alignas(8) float m[12];
    reinterpret_cast<int (*)(float *, const Point *, int)>(ToDrum)(m, &at, 0);
    return {m[3], m[7], m[11]};
}
bool Close(float a, float b, float most) { return std::fabs(a - b) <= most; } // 数でない物は false
bool CellOf(const Point &at, unsigned &cell) {
    if (!(at.x >= 0 && at.z >= 0 && at.x < Tile * TilesPerAcre * Width && at.z < Tile * TilesPerAcre * Height)) return false;
    cell = terrain::At(unsigned(at.x / Tile) / TilesPerAcre, unsigned(at.z / Tile) / TilesPerAcre);
    return true;
}
// 物の高さを決める所。近くに建物があれば、その基点。
Point BaseOf(const Point &at, const town::Slot (&slots)[town::Slots]) {
    Point base = at;
    int best = WithBuilding + 1;
    for (const auto &slot : slots) {
        if (slot.id >= town::EmptyId) continue;
        const int far = std::max(std::abs(int(at.x / Tile) - slot.x), std::abs(int(at.z / Tile) - slot.y));
        if (far < best) { best = far; base = {Tile * slot.x + Tile / 2, 0, Tile * slot.y + Tile / 2}; }
    }
    return base;
}
// 実体の大きさ。すぐ前にある見出しの、次の塊の番地から求める。越えて読むと、隣の物の影をずらしてしまう。
unsigned SizeOf(Address actor) {
    constexpr unsigned NextBlock = 12, Smallest = 0x254, Largest = 0x4000;
    const Address next = memory::Readable(actor - NextBlock, 4) ? At<std::uint32_t>(actor - NextBlock) : 0;
    return next > actor && next - actor <= Largest ? unsigned(next - actor) : Smallest;
}
void ShiftBoxes(Address actor, unsigned size, const Point &from, const Point &by) {
    for (const auto offset : Boxes) {
        if (offset + 24 > size || !memory::Readable(actor + offset, 24)) continue;
        auto *b = &At<float>(actor, offset);
        const bool holds = b[0] <= from.x && from.x <= b[3] && b[1] <= from.y + 64 && from.y - 64 <= b[4] && b[2] <= from.z + 64 && from.z - 64 <= b[5];
        if (!holds || !Close(b[0], from.x, 1024) || !Close(b[3], from.x, 1024) || !Close(b[1], from.y, 1024) || !Close(b[4], from.y, 1024) ||
            !Close(b[2], from.z, 1024) || !Close(b[5], from.z, 1024) || b[3] - b[0] < 1) continue;
        b[1] += by.y; b[4] += by.y;
        b[2] += by.z; b[5] += by.z; // 駅は 2 つ持つので、続けて探す
    }
}
void ShiftShadows(Address actor, unsigned size, const Point &from, const Point &by, std::vector<Address> &done) {
    for (const auto offset : Shadows) {
        if (offset + 4 > size || !memory::Readable(actor + offset, 4)) continue;
        const Address shadow = At<std::uint32_t>(actor, offset);
        if (shadow < ShadowsBegin || shadow > ShadowsEnd - ShadowBytes || (shadow & 3) || std::find(done.begin(), done.end(), shadow) != done.end()) continue;
        if (At<float>(shadow) != 1.0f || !Close(At<float>(shadow, ShadowX), from.x, Near) || !Close(At<float>(shadow, ShadowY), from.y, Near) ||
            !Close(At<float>(shadow, ShadowZ), from.z, Near)) continue;
        At<float>(shadow, ShadowY) += by.y;
        At<float>(shadow, ShadowZ) += by.z;
        done.push_back(shadow);
    }
}
void HideCommand(Address actor) {
    using namespace generated;
    const Address manager = At<std::uint32_t>(g_BsStrcMgr_addr), shadow = At<std::uint32_t>(g_BsShadowMapMgr_addr), table = At<std::uint32_t>(g_BsShadowMapCommands_addr);
    if (!manager || !shadow || !table) return;
    const auto count = std::min(At<std::uint32_t>(manager, BridgeList), At<std::uint32_t>(shadow, CommandCount));
    const Address list = At<std::uint32_t>(manager, BridgeList + 8);
    for (unsigned i = 0; list && i < count && i < town::Slots; ++i)
        if (At<std::uint32_t>(list, 4 * i) == actor) At<std::uint32_t>(table, 8 * i + 4) = 0;
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
void Before(const Map &now, const Map &map) {
    moved.clear();
    town::Slot slots[town::Slots];
    const Address processes = At<std::uint32_t>(generated::g_BaseMgr_addr);
    if (!ready || !processes || !town::ReadSlots(slots)) return;
    for (unsigned i = 0; i < ProcessSlots; ++i) {
        const Address actor = At<std::uint32_t>(processes, ProcessStride * i);
        if (!memory::IsHeapPointer(actor) || !memory::Readable(actor, ActorBytes)) continue;
        if (At<std::uint8_t>(actor, Type) != TypeActor || At<std::uint8_t>(actor, Destroying) || At<std::uint16_t>(actor, Profile) == ProfilePlayer) continue;
        const Point stood = At<Point>(actor, Position), base = BaseOf(stood, slots);
        unsigned cell = 0;
        if (CellOf(stood, cell) && CellOf(base, cell) && now[cell] != map[cell]) moved.push_back({actor, stood, base, Ground(base)});
    }
}
void After() {
    std::vector<Address> done;
    for (const auto &one : moved) {
        const float by = Ground(one.base) - one.ground;
        if (by == 0 || !Close(by, 0, 1024)) continue;
        const Point to{one.stood.x, one.stood.y + by, one.stood.z}, from = Drum(one.stood), next = Drum(to), turned{0, next.y - from.y, next.z - from.z};
        for (const auto offset : HeightCopies)
            if (auto &height = At<float>(one.actor, offset); Close(height, one.stood.y, .01f)) height += by;
        const unsigned size = SizeOf(one.actor);
        ShiftBoxes(one.actor, size, from, turned);
        ShiftShadows(one.actor, size, from, turned, done);
        HideCommand(one.actor);
    }
    moved.clear();
}
} // namespace gohan::game::terrain::actors
#endif
