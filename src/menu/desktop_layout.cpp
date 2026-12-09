#include "menu/desktop_layout.hpp"
#include <algorithm>

namespace gohan::menu::desktop {
Rect ContentRect(const Rect &w) {
    return {w.x + 1, w.y + kContentTop, w.width - 2, w.height - kContentTop - kStatusHeight};
}

int ContentHeight(bool icons, int count) {
    if (count <= 0) return 0;
    if (icons) return kIconsTop + (count + kIconColumns - 1) / kIconColumns * kIconCell;
    return kRowsTop + (count - 1) * kRowPitch + kRowHeight + 2;
}

int MaxScroll(const Window &w, bool icons, int count) {
    return std::max(0, ContentHeight(icons, count) - ContentRect(w.rect).height);
}

int IconColumnWidth(const Rect &w) { return (w.width - 2 - 8) / kIconColumns; }

int ItemAt(const Window &w, bool icons, int x, int y) {
    const Rect c = ContentRect(w.rect);
    if (!c.Contains(x, y)) return -1;
    const int dy = y - c.y + w.place.scroll;
    if (icons) {
        const int left = w.rect.x + 1 + 4, cw = IconColumnWidth(w.rect);
        if (x < left || cw <= 0 || dy < kIconsTop) return -1;
        const int col = (x - left) / cw, row = (dy - kIconsTop) / kIconCell;
        if (col >= kIconColumns || (dy - kIconsTop) % kIconCell >= kIconCell - 2) return -1;
        return row * kIconColumns + col;
    }
    const int ry = dy - kRowsTop;
    return ry < 0 || ry % kRowPitch >= kRowHeight ? -1 : ry / kRowPitch;
}

bool InItemArea(const Window &w, bool icons, int x, int y, int count) {
    const Rect c = ContentRect(w.rect);
    if (count <= 0 || !c.Contains(x, y)) return false;
    const int dy = y - c.y + w.place.scroll;
    if (icons) {
        const int left = w.rect.x + 1 + 4, cw = IconColumnWidth(w.rect);
        if (x < left || cw <= 0 || dy < kIconsTop) return false;
        const int col = (x - left) / cw, row = (dy - kIconsTop) / kIconCell;
        return col < kIconColumns && row * kIconColumns + col < count;
    }
    const int ry = dy - kRowsTop;
    return ry >= 0 && ry < (count - 1) * kRowPitch + kRowHeight;
}

bool BackAt(const Window &w, int x, int y) {
    const int ay = w.rect.y + 2 + kTitleHeight;
    return y >= ay && y < ay + kAddressHeight && x >= w.rect.x + 1 && x < w.rect.x + 15;
}

const TaskButton *TaskbarLayout::At(int x, int y) const {
    for (unsigned i = 0; i < count; ++i)
        if (buttons[i].rect.Contains(x, y)) return &buttons[i];
    return nullptr;
}
} // namespace gohan::menu::desktop
