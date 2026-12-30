#include "features/map_editor/rules.hpp"

namespace gohan::features::map_editor::rules {
namespace {
constexpr int Count = static_cast<int>(Mode::Count);
constexpr int MarkRing = 2;                                 // 中心から 5×5 の輪郭
int Floor(float v) { const int i = static_cast<int>(v); return static_cast<float>(i) > v ? i - 1 : i; }
int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
bool InVillage(int x, int y) { return x >= 0 && y >= 0 && x < TilesX && y < TilesY; }
}

Mode Cycle(Mode m, bool down) {
    const int now = static_cast<int>(m);
    return static_cast<Mode>(down ? (now + 1) % Count : (now + Count - 1) % Count);
}
int StepRange(int side, bool grow) { return Clamp(grow ? side + 2 : side - 2, 1, MaxRange); }
int RangeSide(int side, Mode m) { return m == Mode::Pick ? 1 : Clamp(side, 1, MaxRange); }

View MakeView(Cell at, int level) {
    View v;
    v.at = at;
    v.tile = Levels[Clamp(level, 0, LevelCount - 1)];
    v.cols = MapW / v.tile; v.rows = MapH / v.tile;
    v.left = Clamp(at.x - v.cols / 2, 0, TilesX - v.cols);
    v.top = Clamp(at.y - v.rows / 2, 0, TilesY - v.rows);
    return v;
}
void TileCoord(const View &v, int px, int py, float &fx, float &fy) {
    fx = static_cast<float>(px - MapX) / static_cast<float>(v.tile);
    fy = static_cast<float>(py - MapY) / static_cast<float>(v.tile);
}
bool TouchTile(const View &v, int px, int py, Cell &out) {
    const int x = px - MapX, y = py - MapY;
    if (x < 0 || y < 0 || x >= v.cols * v.tile || y >= v.rows * v.tile) return false;
    out = {v.left + x / v.tile, v.top + y / v.tile};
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
Cell GridAt(const View &v, int px, int py) {
    float fx, fy;
    TileCoord(v, px, py, fx, fy);
    return {v.left + Clamp(Floor(fx + 0.5f), 0, v.cols), v.top + Clamp(Floor(fy + 0.5f), 0, v.rows)};
}
bool RectFromGrid(Cell a, Cell b, Rect &out) {
    const int x0 = a.x < b.x ? a.x : b.x, x1 = a.x < b.x ? b.x : a.x;
    const int y0 = a.y < b.y ? a.y : b.y, y1 = a.y < b.y ? b.y : a.y;
    if (x0 == x1 || y0 == y1) return false;
    out = {x0, y0, x1 - 1, y1 - 1};
    return true;
}
Rect CenterRange(Cell at, int side) {
    const int h = side / 2;
    return {at.x - h, at.y - h, at.x + h, at.y + h};
}
Rect Bounding(Rect a, Rect b) {
    return {a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}
bool NearView(Cell at, int x, int y) {
    constexpr int Reach = Near / 2 + NearMargin;
    return x >= at.x - Reach && y >= at.y - Reach && x <= at.x + Reach && y <= at.y + Reach && InVillage(x, y);
}
// ゲームの家具の移動と同じ揺れ止め: 境目から CarryHysteresis 以内なら前のずれのまま。
int SnapAxis(float pixels, int tile, int previous) {
    const float f = pixels / static_cast<float>(tile);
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

unsigned MarkCells(Cell at, Cell *out) {
    unsigned n = 0;
    constexpr int c = Near / 2;
    for (int j = -c; j <= c; ++j)
        for (int i = -c; i <= c; ++i) {
            const int dx = i < 0 ? -i : i, dy = j < 0 ? -j : j;
            const int ring = dx > dy ? dx : dy;
            if (ring == 0 || ring == MarkRing || !InVillage(at.x + i, at.y + j)) continue;
            out[n++] = {at.x + i, at.y + j};
        }
    return n;
}

Bounds BoundsFromAcres(int ax0, int ay0, int ax1, int ay1) {
    Bounds b;
    if (ax0 < 0 || ay0 < 0 || ax1 < ax0 || ay1 < ay0 || ax1 >= TilesX / 16 || ay1 >= TilesY / 16) return b;
    b.x0 = ax0 * 16; b.y0 = ay0 * 16;
    b.x1 = ax1 * 16 + 15; b.y1 = ay1 * 16 + 15;
    return b;
}
Cell Clamp(const Bounds &b, Cell at) { return {Clamp(at.x, b.x0, b.x1), Clamp(at.y, b.y0, b.y1)}; }

unsigned CursorCells(const View3D &v, CursorCell *out, unsigned capacity) {
    unsigned n = 0;
    auto add = [&](int x, int y, std::uint8_t dims) { if (n < capacity) out[n++] = {{x, y}, dims}; };
    // 持ち上げている間は、行き先のうち、真ん中のマスの周りだけ。
    if (v.carrying) {
        for (unsigned k = 0; k < v.destination_count && n < capacity; ++k) {
            const auto c = v.destinations[k];
            if (NearView(v.at, c.x, c.y)) add(c.x, c.y, 0);
        }
        return n;
    }
    const bool finger = v.finger && !v.dragging;
    if (finger) add(v.finger_cell.x, v.finger_cell.y, 0);
    if (v.mode == Mode::Place && v.name && !(finger && v.name_cell == v.finger_cell) && NearView(v.at, v.name_cell.x, v.name_cell.y))
        add(v.name_cell.x, v.name_cell.y, 0);
    if (v.mode == Mode::Select && v.selection)
        for (int y = v.selected.y0; y <= v.selected.y1 && n < capacity; ++y)
            for (int x = v.selected.x0; x <= v.selected.x1 && n < capacity; ++x) {
                if (!NearView(v.at, x, y) || (finger && x == v.finger_cell.x && y == v.finger_cell.y) || !v.ShownSelected(x, y)) continue;
                add(x, y, 0);
            }
    if (v.center) {
        const Rect c = CenterRange(v.at, v.side);
        const int cx = v.at.x, cy = v.at.y;
        const unsigned before = n;
        for (int y = c.y0; y <= c.y1 && n < capacity; ++y)
            for (int x = c.x0; x <= c.x1 && n < capacity; ++x) {
                if (!NearView(v.at, x, y)) continue;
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
            if (x == v.at.x && y == v.at.y) return Tint::White;
        } else if (CenterRange(v.at, v.side).Has(x, y)) return mark;
    }
    return v.mode == Mode::Select && v.ShownSelected(x, y) ? mark : Tint::None;
}
} // namespace gohan::features::map_editor::rules
