#include "features/map_editor/rules.hpp"

namespace gohan::features::map_editor::rules {
namespace {
constexpr int Count = static_cast<int>(Mode::Count);
constexpr int MarkRing = 2;                                 // 中心から 5×5 の輪郭
constexpr float SnapBias = Tile * 0.5f - 1.0f;              // 吸着の寄せ（ちょうど半分はやや 0 寄り）
constexpr float SnapOrigin = (View % 2 != 0) ? Tile * 0.5f : 0.0f; // 奇数マスは格子線が中心から半マスずれる
int Floor(float v) { const int i = static_cast<int>(v); return static_cast<float>(i) > v ? i - 1 : i; }
int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
bool InVillage(int x, int y) { return x >= 0 && y >= 0 && x < TilesX && y < TilesY; }
}

Mode Cycle(Mode m, bool down) {
    const int now = static_cast<int>(m);
    return static_cast<Mode>(down ? (now + 1) % Count : (now + Count - 1) % Count);
}
int StepRange(int side, bool grow) { return Clamp(grow ? side + 2 : side - 2, 1, MaxRange); }
int RangeSide(int side, Mode m) { return m == Mode::Pick ? 1 : Clamp(side, 1, View); }

void TileCoord(Origin o, int px, int py, float &fx, float &fy) {
    const float lx = static_cast<float>(px) - 160.0f, ly = 120.0f - static_cast<float>(py);
    const float half = static_cast<float>(View) * 0.5f * Tile;
    fx = (lx - (o.x - half)) / Tile;
    fy = ((o.y + half) - ly) / Tile;
}
bool TouchTile(Origin o, int vx, int vy, int px, int py, Cell &out) {
    float fx, fy;
    TileCoord(o, px, py, fx, fy);
    if (fx < 0.0f || fy < 0.0f || fx >= static_cast<float>(View) || fy >= static_cast<float>(View)) return false;
    out = {vx + static_cast<int>(fx), vy + static_cast<int>(fy)};
    return true;
}
// 格子の走査。縦と横の境目に同時に着く時は縦を先に進める。
unsigned Trace(float ax, float ay, float bx, float by, Cell *out, unsigned capacity) {
    if (!capacity) return 0;
    int cx = Floor(ax), cy = Floor(ay);
    const int ex = Floor(bx), ey = Floor(by);
    const float dx = bx - ax, dy = by - ay;
    const int sx = dx > 0.0f ? 1 : -1, sy = dy > 0.0f ? 1 : -1;
    constexpr float Far = 1.0e30f;
    const float tdx = dx != 0.0f ? (dx > 0.0f ? 1.0f / dx : -1.0f / dx) : Far;
    const float tdy = dy != 0.0f ? (dy > 0.0f ? 1.0f / dy : -1.0f / dy) : Far;
    float tmx = dx != 0.0f ? (dx > 0.0f ? static_cast<float>(cx + 1) - ax : ax - static_cast<float>(cx)) * tdx : Far;
    float tmy = dy != 0.0f ? (dy > 0.0f ? static_cast<float>(cy + 1) - ay : ay - static_cast<float>(cy)) * tdy : Far;
    unsigned n = 0;
    out[n++] = {cx, cy};
    for (unsigned guard = 0; guard < TraceSteps && n < capacity && (cx != ex || cy != ey); ++guard) {
        if (tmx < tmy) { cx += sx; tmx += tdx; }
        else { cy += sy; tmy += tdy; }
        out[n++] = {cx, cy};
    }
    return n;
}
float SnapLine(float u) {
    const float bias = u < 0.0f ? -SnapBias : SnapBias;
    return static_cast<float>(static_cast<int>((u + bias + SnapOrigin) / Tile)) * Tile - SnapOrigin;
}
Cell GridAt(Origin o, int vx, int vy, int px, int py) {
    const float half = static_cast<float>(View) * 0.5f;
    const float ux = SnapLine((static_cast<float>(px) - 160.0f) - o.x);
    const float uy = SnapLine((120.0f - static_cast<float>(py)) - o.y);
    // (Tile の倍数 − SnapOrigin) / Tile + half は整数。
    const int ix = Clamp(static_cast<int>(ux / Tile + half), 0, View);
    const int iy = Clamp(static_cast<int>(half - uy / Tile), 0, View);
    return {vx + ix, vy + iy};
}
bool RectFromGrid(Cell a, Cell b, Rect &out) {
    const int x0 = a.x < b.x ? a.x : b.x, x1 = a.x < b.x ? b.x : a.x;
    const int y0 = a.y < b.y ? a.y : b.y, y1 = a.y < b.y ? b.y : a.y;
    if (x0 == x1 || y0 == y1) return false;
    out = {x0, y0, x1 - 1, y1 - 1};
    return true;
}
Rect CenterRange(int vx, int vy, int side) {
    const int h = side / 2, cx = vx + View / 2, cy = vy + View / 2;
    return {cx - h, cy - h, cx + h, cy + h};
}
Rect Bounding(Rect a, Rect b) {
    return {a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}
bool NearView(int vx, int vy, int x, int y) {
    return x >= vx - NearMargin && y >= vy - NearMargin && x < vx + View + NearMargin && y < vy + View + NearMargin &&
        InVillage(x, y);
}
// ゲームの家具の移動と同じ揺れ止め: 境目から CarryHysteresis 以内なら前のずれのまま。
int SnapAxis(float pixels, int previous) {
    const float f = pixels / Tile;
    const int r = Floor(f + 0.5f);
    if (r == previous) return previous;
    if (r == previous + 1 || r == previous - 1) {
        const float d = f - (static_cast<float>(r < previous ? r : previous) + 0.5f);
        if (d < CarryHysteresis && d > -CarryHysteresis) return previous;
    }
    return r;
}

bool IsEmpty(std::uint32_t value) { return (value & 0x7FFFu) == EmptyItem; }
std::uint16_t PickValue(std::uint32_t value) { return static_cast<std::uint16_t>(value & 0x7FFFu); }
Chip Classify(std::uint32_t value, unsigned category, bool flower) {
    if (value >> 31) return Chip::Buried;
    if ((value & 0x7FFFu) > FgobjMax) return Chip::Yellow;
    if (category == CategoryRock) return Chip::Rock;
    if (category == CategoryDesign) return Chip::Design;
    if (category == CategoryWeed || category == CategoryClover) return Chip::Item;
    if (category == CategoryWilted || flower) return Chip::Flower;
    return Chip::Fgobj;
}

unsigned MarkCells(int vx, int vy, Cell *out) {
    unsigned n = 0;
    const int c = View / 2;
    for (int j = 0; j < View; ++j)
        for (int i = 0; i < View; ++i) {
            const int dx = i > c ? i - c : c - i, dy = j > c ? j - c : c - j;
            const int ring = dx > dy ? dx : dy;
            if (ring == 0 || ring == MarkRing || !InVillage(vx + i, vy + j)) continue;
            out[n++] = {vx + i, vy + j};
        }
    return n;
}

Bounds BoundsFromAcres(int ax0, int ay0, int ax1, int ay1) {
    Bounds b;
    if (ax0 < 0 || ay0 < 0 || ax1 < ax0 || ay1 < ay0 || ax1 >= TilesX / 16 || ay1 >= TilesY / 16) return b;
    b.x0 = ax0 * 16; b.y0 = ay0 * 16;
    b.x1 = (ax1 + 1) * 16 - View; b.y1 = (ay1 + 1) * 16 - View;
    return b;
}
void ClampView(const Bounds &b, int &vx, int &vy) {
    if (vx < b.x0) vx = b.x0;
    if (vy < b.y0) vy = b.y0;
    if (vx > b.x1) vx = b.x1;
    if (vy > b.y1) vy = b.y1;
}

unsigned CursorCells(const View3D &v, CursorCell *out, unsigned capacity) {
    unsigned n = 0;
    auto add = [&](int x, int y, std::uint8_t dims) { if (n < capacity) out[n++] = {{x, y}, dims}; };
    // 持ち上げている間は、行き先のうち盤面の周りのマスだけ。
    if (v.carrying) {
        for (unsigned k = 0; k < v.destination_count && n < capacity; ++k) {
            const auto c = v.destinations[k];
            if (NearView(v.vx, v.vy, c.x, c.y)) add(c.x, c.y, 0);
        }
        return n;
    }
    const bool finger = v.finger && !v.dragging;
    if (finger) add(v.finger_cell.x, v.finger_cell.y, 0);
    if (v.mode == Mode::Place && v.name && !(finger && v.name_cell == v.finger_cell) && NearView(v.vx, v.vy, v.name_cell.x, v.name_cell.y))
        add(v.name_cell.x, v.name_cell.y, 0);
    if (v.mode == Mode::Select && v.selection)
        for (int y = v.selected.y0; y <= v.selected.y1 && n < capacity; ++y)
            for (int x = v.selected.x0; x <= v.selected.x1 && n < capacity; ++x) {
                if (!NearView(v.vx, v.vy, x, y) || (finger && x == v.finger_cell.x && y == v.finger_cell.y) || !v.ShownSelected(x, y)) continue;
                add(x, y, 0);
            }
    if (v.center) {
        const Rect c = CenterRange(v.vx, v.vy, v.side);
        const int cx = v.vx + View / 2, cy = v.vy + View / 2;
        const unsigned before = n;
        for (int y = c.y0; y <= c.y1 && n < capacity; ++y)
            for (int x = c.x0; x <= c.x1 && n < capacity; ++x) {
                if (!NearView(v.vx, v.vy, x, y)) continue;
                bool dup = false;
                for (unsigned i = 0; i < before && !dup; ++i) dup = out[i].cell.x == x && out[i].cell.y == y;
                if (!dup) add(x, y, x == cx && y == cy ? 0 : 1);
            }
    }
    return n;
}
std::uint8_t DesignDims(std::uint8_t dims) { return dims == 1 ? 3 : 2; }

Tint TintAt(const View3D &v, int x, int y) {
    if (v.carrying) return Tint::None; // 持ち上げている間は色を付けない（元の物の色を戻す）
    const Tint mark = v.mode == Mode::Pick ? Tint::Blue : v.mode == Mode::Place ? Tint::White : Tint::Red;
    if (v.finger && !v.dragging && x == v.finger_cell.x && y == v.finger_cell.y) return mark;
    if (v.mode == Mode::Place && v.name && x == v.name_cell.x && y == v.name_cell.y) return mark;
    if (v.center) {
        if (v.mode == Mode::Place) {
            if (x == v.vx + View / 2 && y == v.vy + View / 2) return Tint::White;
        } else if (CenterRange(v.vx, v.vy, v.side).Has(x, y)) return mark;
    }
    return v.mode == Mode::Select && v.ShownSelected(x, y) ? mark : Tint::None;
}
} // namespace gohan::features::map_editor::rules
