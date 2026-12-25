#pragma once
#include "game/terrain_rules.hpp"
#include <algorithm>
#include <vector>

// 隣り合う区画がつながるか。ゲームの区画のデータの、ふちの 16 マスの地面の番号を比べる。PC で試験する。
// 川の番号は流れの向きごとに違うので、並びが同じなら、向きも合っている。
namespace gohan::game::terrain {
enum Side : unsigned { North, South, West, East, Sides };
enum class Tab : std::uint8_t { Fit, River, Pond, Grass, Coast, Count };
inline constexpr unsigned BlockBytes = 2560; // 16×16 マス、1 マス 10 B。+8 が地面の番号
struct Shape {
    std::uint8_t edge[Sides][TilesPerAcre]{};
    Tab tab = Tab::Grass;
    bool town = false, sea_below = false; // sea_below: 線路の列のうち、下が海につながる物
};
inline bool IsRiver(std::uint8_t c) { return (c >= 27 && c <= 34) || c == 148 || c == 150 || c == 152 || c == 154; }
inline bool IsPond(std::uint8_t c) { return c >= 166 && c <= 169; }
enum class Ground : std::uint8_t { Land, Sea, Beach, Wall };
inline constexpr std::uint8_t TrackEdge = 170; // 線路の列の下のふち
inline Ground GroundOf(std::uint8_t c) {
    if (c >= 37 && c <= 41) return Ground::Sea;
    if (c == 22 || c == 128 || (c >= 53 && c <= 55)) return Ground::Beach;
    if (c == 13 || c == 15 || c == TrackEdge || c == 254 || (c >= 136 && c <= 143)) return Ground::Wall;
    return Ground::Land;
}
inline Shape Describe(const std::uint8_t *block, const char *name) {
    Shape s;
    const auto at = [&](unsigned x, unsigned y) { return block[10 * (x + TilesPerAcre * y) + 8]; };
    for (unsigned i = 0; i < TilesPerAcre; ++i) {
        s.edge[North][i] = at(i, 0);
        s.edge[South][i] = at(i, TilesPerAcre - 1);
        s.edge[West][i] = at(0, i);
        s.edge[East][i] = at(TilesPerAcre - 1, i);
    }
    // 名前に _i_ か Mi が付く外周は、島の物。
    // F_F・F_M・F_T は、村に置かれない特別な物。
    s.town = ForTown(name) && !std::strstr(name, "_i_") && !std::strstr(name, "Mi_") && !std::strstr(name, "F_F_") && !std::strstr(name, "F_M_") && !std::strstr(name, "F_T_");
    if (!s.town) return s;
    bool pond = false;
    for (unsigned i = 0; i < TilesPerAcre * TilesPerAcre; ++i) pond = pond || IsPond(block[10 * i + 8]);
    const char kind = name[4];
    s.tab = kind == 'R' || (kind == 'M' && std::strstr(name, "_R_")) ? Tab::River : kind != 'F' ? Tab::Coast : pond ? Tab::Pond : Tab::Grass;
    s.sea_below = kind == 'E' && name[5] == 'n' && std::strstr(name, "_M_");
    return s;
}
inline constexpr Side Opposite[] = {South, North, East, West};
inline bool RiverAt(const Shape &s, Side side) {
    return std::any_of(std::begin(s.edge[side]), std::end(s.edge[side]), IsRiver);
}
// a の side 側に b が来る時。
inline bool Fits(const Shape &a, Side side, const Shape &b) {
    if (side == North) return Fits(b, South, a);
    if (side == West) return Fits(b, East, a);
    const auto &p = a.edge[side], &q = b.edge[Opposite[side]];
    struct Seen { bool river = false, wall = false; int east = 0; } seen[2];
    for (unsigned i = 0; i < TilesPerAcre; ++i)
        for (unsigned k = 0; k < 2; ++k) {
            const auto c = k ? q[i] : p[i];
            seen[k].river = seen[k].river || IsRiver(c);
            seen[k].wall = seen[k].wall || GroundOf(c) == Ground::Wall;
            seen[k].east += (c >= 32 && c <= 34) - (c >= 28 && c <= 30);
        }
    // 滝の所は、崖をはさんで高さが違うので並びは合わない。流れの向きだけを見る。
    if (seen[0].river && seen[1].river && seen[0].wall && seen[1].wall) return (seen[0].east > 0) == (seen[1].east > 0);
    unsigned different = 0;
    for (unsigned i = 0; i < TilesPerAcre; ++i) {
        if (IsRiver(p[i]) || IsRiver(q[i])) {
            if (p[i] != q[i]) return false;
            continue;
        }
        const auto g = GroundOf(p[i]), h = GroundOf(q[i]);
        if (g == h) continue;
        if (side == South && p[i] == TrackEdge && (h == Ground::Land || a.sea_below)) continue;
        if ((g == Ground::Wall && h == Ground::Land) || (g == Ground::Land && h == Ground::Wall)) continue;
        ++different;
    }
    return different <= 2; // 海岸線の少しのずれは、ゲームの村にもある
}
// a の side 側にある b には川が無く、a の川がそこで途切れる時。川の所を除いた地面が合えば、続きをこれから置ける。
inline bool Leads(const Shape &a, Side side, const Shape &b) {
    if (!RiverAt(a, side) || RiverAt(b, Opposite[side])) return false;
    Shape bare = a;
    for (unsigned i = 0; i < TilesPerAcre; ++i) if (IsRiver(bare.edge[side][i])) bare.edge[side][i] = b.edge[Opposite[side]][i];
    return Fits(bare, side, b);
}
enum class Match : std::uint8_t { No, Leads, Full }; // Leads: 来ている川にはつながり、続きの区画がまだ無い
inline Match Around(std::span<const Shape> shapes, const Map &map, unsigned cell, std::uint16_t number) {
    const unsigned x = cell % Width, y = cell / Width;
    bool full = true, joined = false;
    const auto ok = [&](bool inside, Side side, unsigned other) {
        if (!inside || map[other] >= shapes.size()) return true;
        const auto &next = shapes[map[other]];
        joined = joined || RiverAt(next, Opposite[side]);
        if (Fits(shapes[number], side, next)) return true;
        full = false;
        return Leads(shapes[number], side, next);
    };
    if (!(ok(y > 0, North, cell - Width) && ok(y + 1 < Height, South, cell + Width) && ok(x > 0, West, cell - 1) && ok(x + 1 < Width, East, cell + 1))) return Match::No;
    return full ? Match::Full : joined ? Match::Leads : Match::No; // 川の来ていない所では、途切れる川を勧めない
}
struct Choice { std::uint16_t number; bool fits; }; // fits: つながるか、来ている川を続けられる
// 一覧に出す物。全部の側がつながる物、来ている川を続けられる物の順に先。「つながる」はその 2 つだけ（今の物は必ず入れる）。
inline std::vector<Choice> Choices(std::span<const Shape> shapes, const Map &map, unsigned cell, Tab tab) {
    std::vector<Choice> out, leads, rest;
    for (std::uint16_t n = 0; n < shapes.size(); ++n) {
        if (!shapes[n].town || (tab != Tab::Fit && shapes[n].tab != tab)) continue;
        const auto match = Around(shapes, map, cell, n);
        if (match == Match::Leads) leads.push_back({n, true});
        else if (match == Match::Full || (tab == Tab::Fit && n == map[cell])) out.push_back({n, match == Match::Full});
        else if (tab != Tab::Fit) rest.push_back({n, false});
    }
    out.insert(out.end(), leads.begin(), leads.end());
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}
} // namespace gohan::game::terrain
