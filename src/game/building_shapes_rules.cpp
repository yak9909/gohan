#include "game/building_shapes.hpp"

namespace gohan::game::shapes {
namespace {
constexpr int Side = 16, Origin = 7, Stride = 160, CellBytes = 10, AttributeByte = 8;
void Push(Shape &s, int c, int r) {
    if (s.count >= MaxCells) return;
    s.dx[s.count] = std::int8_t(c - Origin);
    s.dy[s.count] = std::int8_t(r - Origin);
    ++s.count;
}
} // namespace

void FromFootprint(const std::uint8_t *fp, bool (*blocks)(std::uint8_t), Shape &s) {
    s = {};
    if (fp) {
        int top = Side, bottom = -1, left = Side, right = -1;
        for (int r = 0; r < Side; ++r)
            for (int c = 0; c < Side; ++c) {
                const auto code = fp[Stride * r + CellBytes * c + AttributeByte];
                if (!code) continue;
                if (r < top) top = r;
                if (r > bottom) bottom = r;
                if (c < left) left = c;
                if (c > right) right = c;
                if (blocks(code)) Push(s, c, r);
            }
        if (!s.count && bottom >= 0) // 植えられないマスが無い: 範囲を一回り削る
            for (int r = top + 1; r <= bottom - 1; ++r)
                for (int c = left + 1; c <= right - 1; ++c) Push(s, c, r);
    }
    if (!s.count) { s.dx[0] = s.dy[0] = 0; s.count = 1; } // 削って残らない形など: 基点の 1 マス
}

int Hovered(const town::Slot (&slots)[town::Slots], const Shape *(*shape_of)(std::uint16_t), int x, int y) {
    int best = -1, best_distance = 0x7FFFFFFF;
    bool best_covers = false;
    for (unsigned i = 0; i < town::Slots; ++i) {
        const auto &slot = slots[i];
        if (!town::rules::IsBuilding(slot.id)) continue;
        const auto &shape = *shape_of(slot.id);
        const bool covers = shape.Covers(slot.x, slot.y, x, y);
        if (!covers && !shape.Covers(slot.x, slot.y, x - 1, y) && !shape.Covers(slot.x, slot.y, x + 1, y) &&
            !shape.Covers(slot.x, slot.y, x, y - 1) && !shape.Covers(slot.x, slot.y, x, y + 1))
            continue;
        const int dx = int(slot.x) - x, dy = int(slot.y) - y;
        const int distance = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        if (distance < best_distance || (distance == best_distance && covers && !best_covers)) {
            best_distance = distance;
            best = int(i);
            best_covers = covers;
        }
    }
    return best;
}
} // namespace gohan::game::shapes
