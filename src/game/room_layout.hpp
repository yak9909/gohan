#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// 部屋の内装の写し（SD へ保存する形）と、部屋へ置き直す順の計画。ゲームに触れない計算だけ。
// 旧版の保存と同じ形（版 1、624 B）なので、前に保存した枠もそのまま読める。
namespace gohan::game::room_layout {
inline constexpr unsigned MaxFurniture = 48, MapSize = 16, MaxCells = 9, Layers = 2;
struct Item { std::uint16_t id, flags; };
struct Record {
    Item item; // 向きは flags の上 2 ビットから rotation へ分ける
    std::uint8_t x, z, rotation, layer; // layer 1 = 家具の上
    std::uint32_t reserved;
};
struct Bounds { // 両端を含む
    int min_x, min_z, max_x, max_z;
    bool operator==(const Bounds &) const = default;
};
struct Snapshot {
    char magic[8];
    std::uint32_t version, bytes, checksum;
    Bounds bounds;
    Item wallpaper, flooring;
    std::uint8_t wall_variant, floor_variant;
    std::uint16_t count;
    Record records[MaxFurniture];
};
static_assert(sizeof(Record) == 12 && sizeof(Snapshot) == 624);
inline constexpr char Magic[8] = "GHROOM1";

inline std::uint32_t Checksum(const Snapshot &s) {
    const auto *bytes = reinterpret_cast<const std::uint8_t *>(&s);
    std::uint32_t hash = 2166136261u;
    for (std::size_t i = 0; i < sizeof(s); ++i) { // 自分の欄は 0 とみなす
        const bool own = i - offsetof(Snapshot, checksum) < sizeof(s.checksum);
        hash = (hash ^ (own ? 0u : bytes[i])) * 16777619u;
    }
    return hash;
}
inline void Seal(Snapshot &s) {
    std::memcpy(s.magic, Magic, sizeof(Magic));
    s.version = 1;
    s.bytes = sizeof(s);
    s.checksum = Checksum(s);
}
inline bool ValidBounds(const Bounds &b) {
    return b.min_x >= 0 && b.min_z >= 0 && b.max_x < int(MapSize) && b.max_z < int(MapSize) && b.min_x <= b.max_x && b.min_z <= b.max_z;
}
inline bool Valid(const Snapshot &s) {
    if (std::memcmp(s.magic, Magic, sizeof(Magic)) || s.version != 1 || s.bytes != sizeof(s) || s.count > MaxFurniture ||
        s.checksum != Checksum(s) || !ValidBounds(s.bounds))
        return false;
    constexpr Record Empty{};
    for (unsigned i = 0; i < MaxFurniture; ++i) {
        const auto &r = s.records[i];
        if (r.reserved || r.rotation > 3 || r.layer >= Layers || r.x >= MapSize || r.z >= MapSize) return false;
        if (i < s.count ? (r.item.flags & 0xC000u) != 0 : std::memcmp(&r, &Empty, sizeof(r)) != 0) return false;
    }
    return true;
}

// 家具 1 つが占めるマス。大きさはゲームに聞く。
struct Shape {
    bool wall = false, supports = false; // 壁掛け・上に物を載せられる
    unsigned count = 0;
    int x[MaxCells]{}, z[MaxCells]{};
};
struct Plan {
    unsigned count = 0, clipped = 0; // 置く数と、範囲の外なので置かない数
    std::uint8_t order[MaxFurniture]{};
};
inline bool Inside(const Bounds &b, int x, int z) { return x >= b.min_x && x <= b.max_x && z >= b.min_z && z <= b.max_z; }
// 向き rotation の壁掛けが付く壁のマスか。
inline bool OnWall(const Bounds &b, int x, int z, unsigned rotation) {
    switch (rotation) {
    case 0: return z == b.min_z - 1 && x >= b.min_x && x <= b.max_x;
    case 1: return x == b.min_x - 1 && z >= b.min_z && z <= b.max_z;
    case 2: return z == b.max_z + 1 && x >= b.min_x && x <= b.max_x;
    case 3: return x == b.max_x + 1 && z >= b.min_z && z <= b.max_z;
    default: return false;
    }
}
// 写しの配置に無理が無いかを全部確かめてから、dest の部屋へ置く順（床・壁・上に載る物）を決める。
// 同じ大きさの部屋で置けない物がある時も false（黙って減らさない）。
// shape(記録, Shape &) → ゲームの形を取れたか。native_wall(x, z, 向き) → 今の部屋で本当に壁か。
template <class GetShape, class NativeWall>
bool MakePlan(const Snapshot &s, const Bounds &dest, GetShape shape, NativeWall native_wall, Plan &out) {
    if (!Valid(s) || !ValidBounds(dest)) return false;
    Shape shapes[MaxFurniture];
    std::int8_t owner[Layers][MapSize][MapSize]; // マスを占める記録の番号
    std::memset(owner, -1, sizeof(owner));
    bool keep[MaxFurniture]{};
    for (unsigned i = 0; i < s.count; ++i) {
        const auto &r = s.records[i];
        auto &g = shapes[i];
        if (!shape(r, g) || !g.count || g.count > MaxCells || (g.wall && r.layer)) return false;
        keep[i] = true;
        for (unsigned n = 0; n < g.count; ++n) {
            const int x = g.x[n], z = g.z[n];
            if (x < 0 || x >= int(MapSize) || z < 0 || z >= int(MapSize)) return false;
            auto &cell = owner[r.layer][z][x];
            if (cell != -1 || !(g.wall ? OnWall(s.bounds, x, z, r.rotation) : Inside(s.bounds, x, z))) return false;
            cell = std::int8_t(i);
            if (!(g.wall ? OnWall(dest, x, z, r.rotation) && native_wall(x, z, unsigned(r.rotation)) : Inside(dest, x, z))) keep[i] = false;
        }
    }
    // 上の物は、1 つの台の上に収まっている事。台を置かないなら上の物も置かない。
    for (unsigned i = 0; i < s.count; ++i) {
        if (!s.records[i].layer) continue;
        const auto &g = shapes[i];
        const int parent = owner[0][g.z[0]][g.x[0]];
        if (parent < 0 || !shapes[parent].supports || shapes[parent].wall) return false;
        for (unsigned n = 1; n < g.count; ++n) if (owner[0][g.z[n]][g.x[n]] != parent) return false;
        if (!keep[parent]) keep[i] = false;
    }
    out = {};
    for (unsigned phase = 0; phase < 3; ++phase)
        for (unsigned i = 0; i < s.count; ++i)
            if (keep[i] && phase == (s.records[i].layer ? 2u : shapes[i].wall ? 1u : 0u)) out.order[out.count++] = std::uint8_t(i);
    out.clipped = s.count - out.count;
    return !(s.bounds == dest) || !out.clipped;
}
} // namespace gohan::game::room_layout
