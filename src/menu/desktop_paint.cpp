#include "menu/desktop_paint.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace gohan::menu::desktop {
namespace {
using SRect = gohan::menu::Rect;

// 色（0xAARRGGBB、第 4 節の表）。
constexpr u32 Argb(unsigned a, unsigned r, unsigned g, unsigned b) { return a << 24 | r << 16 | g << 8 | b; }
// 色の不透明度だけを替える。
constexpr u32 WithAlpha(u32 color, unsigned a) { return Argb(a, color >> 16 & 255, color >> 8 & 255, color & 255); }
constexpr u32 kPanel = Argb(199, 0x18, 0x1A, 0x1D), kEdge = 0xFF20272Fu, kTitleBand = Argb(72, 0, 0, 0);
constexpr u32 kText = 0xFFD5DADFu, kSelText = 0xFFFBFDFDu, kSub = 0xFFA4A9AEu, kDisabled = 0xFF69727Au;
constexpr u32 kAccent = 0xFF189FFEu, kPending = 0xFFF2B84Bu, kHover = Argb(30, 255, 255, 255);
constexpr u32 kField = Argb(200, 0x0D, 0x14, 0x1C), kTaskTint = Argb(14, 255, 255, 255);
constexpr u32 kBar = Argb(199, 0x18, 0x1A, 0x1D);
constexpr int kTextDrop = 3; // 行の上端から字の上端まで（ゲームの書体 0.5625 倍、字面 9 画素を 15 の帯の中央に）
constexpr std::size_t kChildren = 64;

void FillRect(Surface &s, int x, int y, int w, int h, u32 c) { s.Fill(SRect{x, y, w, h}, c); }

// フォルダの絵。大 20×15、小 11×8。
void Folder(Surface &s, int x, int y, bool small, bool lit) {
    const u32 body = lit ? kText : kSub, tab = lit ? kSelText : kText;
    if (small) {
        FillRect(s, x, y, 4, 1, tab);
        FillRect(s, x, y + 1, 11, 7, body);
        return;
    }
    FillRect(s, x, y, 8, 2, tab);
    FillRect(s, x, y + 2, 20, 13, body);
    FillRect(s, x + 1, y + 4, 18, 1, tab);
}

// 歯車（15×15）。8 枚の歯と真ん中の穴を、横の帯の組み合わせで描く。
void Gear(Surface &s, int x, int y, bool lit) {
    const u32 c = lit ? kText : kSub;
    // 輪（外 11、内の穴 5）
    FillRect(s, x + 4, y + 2, 7, 11, c);
    FillRect(s, x + 2, y + 4, 11, 7, c);
    FillRect(s, x + 3, y + 3, 9, 9, c);
    // 歯（上下左右と斜め）
    FillRect(s, x + 6, y, 3, 2, c); FillRect(s, x + 6, y + 13, 3, 2, c);
    FillRect(s, x, y + 6, 2, 3, c); FillRect(s, x + 13, y + 6, 2, 3, c);
    FillRect(s, x + 1, y + 1, 2, 2, c); FillRect(s, x + 12, y + 1, 2, 2, c);
    FillRect(s, x + 1, y + 12, 2, 2, c); FillRect(s, x + 12, y + 12, 2, 2, c);
    // 穴
    FillRect(s, x + 6, y + 5, 3, 5, kPanel | 0xFF000000u);
    FillRect(s, x + 5, y + 6, 5, 3, kPanel | 0xFF000000u);
}

// 詳細の行の左の印（11×9）: フォルダ・丸（切り替え）・▶（実行）・#（数）・≡（選択）。
void KindMark(Surface &s, Control control, int x, int y) {
    switch (control) {
    case Control::Folder: Folder(s, x, y + 1, true, false); return;
    case Control::Action:
        for (int i = 0; i < 4; ++i) FillRect(s, x + 3 + i, y + i, 1, 9 - 2 * i, kSub);
        return;
    case Control::Toggle:
        FillRect(s, x + 3, y + 2, 5, 5, kSub);
        FillRect(s, x + 2, y + 3, 7, 3, kSub);
        return;
    case Control::Number: case Control::Slider:
        FillRect(s, x + 3, y, 1, 9, kSub); FillRect(s, x + 7, y, 1, 9, kSub);
        FillRect(s, x + 1, y + 2, 9, 1, kSub); FillRect(s, x + 1, y + 6, 9, 1, kSub);
        return;
    default:
        for (int dy : {1, 4, 7}) FillRect(s, x + 1, y + dy, 9, 1, kSub);
        return;
    }
}

// 題の右の ×（7×7 の対角線）。
void CloseMark(Surface &s, int x, int y, u32 c) {
    for (int i = 0; i < 7; ++i) {
        FillRect(s, x + i, y + i, 1, 1, c);
        FillRect(s, x + 6 - i, y + i, 1, 1, c);
    }
}

bool IsIcons(const Window &w, u16 root) { return w.place.folder == root; }
u16 EngineFolder(u16 place, u16 root) { return place == root ? kNoItem : place; }
const char *FolderName(const Engine &e, u16 place, u16 root, const char *root_name) {
    return place == root ? root_name : e.Def(place).label;
}

// 値の欄（右端 right に揃える）。戻り値は欄の左端。
int Value(Surface &s, const Engine &e, u16 item, int right, int top) {
    const ItemDef &d = e.Def(item);
    const RowView v = e.View(item);
    if (d.control == Control::Folder) {
        s.Sprite(right - 6, top + 4, "chevron", kAccent);
        return right - 6;
    }
    if (d.control == Control::Toggle) {
        // 切り替え: チェックの箱の部品（今の一覧と同じ形。ON は色だけ強調の青。2026-12-09 利用者の指定）。
        const bool on = std::strcmp(v.value, "OFF") != 0;
        s.Sprite(right - 9, top + 3, on ? "check.on.blue" : "check.off", v.disabled ? kDisabled : 0xFFFFFFFFu);
        return right - 9;
    }
    if (v.button) {
        // 実行・開くは暗い地と白字、予約は琥珀の縁と字、OK・起動中は青の縁と字（起動中は青の塗り）。
        const bool reserved = !std::strcmp(v.value, "予約"), started = !std::strcmp(v.value, "起動中");
        const bool ok = !std::strcmp(v.value, "OK") || started;
        const u32 edge = v.disabled ? kEdge : reserved ? kPending : ok ? kAccent : kSub;
        const u32 ink = v.disabled ? kDisabled : reserved ? kPending : ok && !started ? kAccent : kSelText;
        const int w = s.Measure(v.value) + 12;
        const SRect box{right - w, top + 1, w, 13};
        FillRect(s, box.x, box.y, box.w, box.h, started ? kAccent : Argb(200, 0x0D, 0x14, 0x1C));
        s.Outline(box, edge);
        s.Text(right - w + 6, top + kTextDrop, v.value, ink);
        return right - w;
    }
    char trimmed[kLineBytes];
    const auto text = Trim(s, v.value, 80, trimmed, sizeof(trimmed));
    const int w = s.Measure(text);
    s.Text(right - w, top + kTextDrop, text, v.disabled ? kDisabled : v.pending ? kPending : kSub);
    return right - w;
}

void Details(Surface &s, const PaintInput &in, const Window &w, const u16 *items, int count, int hover) {
    const Engine &e = *in.engine;
    const Rect c = ContentRect(w.rect);
    const int x = w.rect.x + 1, width = w.rect.width - 2;
    for (int i = std::max(0, (w.place.scroll - kRowsTop) / kRowPitch); i < count; ++i) {
        const int top = c.y + kRowsTop + i * kRowPitch - w.place.scroll;
        if (top >= c.y + c.height) break;
        const u16 item = items[i];
        const ItemDef &d = e.Def(item);
        const RowView v = e.View(item);
        if (i == hover) FillRect(s, x + 3, top, width - 6, kRowHeight, kHover);
        KindMark(s, d.control, x + 7, top + 3);
        if (e.State(item).hotkey && d.control != Control::Folder) s.Sprite(x + 4, top + 1, "hotkey", kAccent);
        const int value_left = Value(s, e, item, x + width - 6, top);
        char trimmed[kLineBytes];
        const int room = value_left - (x + 22) - 8 - (v.pending ? 6 : 0);
        const auto label = Trim(s, d.label, room, trimmed, sizeof(trimmed));
        const u32 ink = v.disabled ? kDisabled : v.pending ? kPending : i == hover ? kSelText : kText;
        s.Text(x + 22, top + kTextDrop, label, ink);
        if (v.pending) FillRect(s, x + 22 + s.Measure(label) + 3, top + 6, 3, 3, kPending);
    }
}

void Icons(Surface &s, const PaintInput &in, const Window &w, const u16 *items, int count, int hover) {
    const Engine &e = *in.engine;
    const Rect c = ContentRect(w.rect);
    const int x = w.rect.x + 1, cw = IconColumnWidth(w.rect);
    for (int i = 0; i < count; ++i) {
        const int cx = x + 4 + (i % kIconColumns) * cw;
        const int cy = c.y + kIconsTop + (i / kIconColumns) * kIconCell - w.place.scroll;
        if (cy + kIconCell <= c.y) continue;
        if (cy >= c.y + c.height) break;
        const bool lit = i == hover;
        if (lit) FillRect(s, cx + 2, cy, cw - 4, kIconCell - 2, kHover);
        const u16 item = items[i];
        const bool settings = e.InSettingsTree(item) && e.Def(item).control == Control::Folder;
        if (settings) Gear(s, cx + (cw - 15) / 2, cy + 5, lit);
        else Folder(s, cx + (cw - 20) / 2, cy + 5, false, lit);
        char trimmed[kLineBytes];
        const auto label = Trim(s, e.Def(item).label, cw - 4, trimmed, sizeof(trimmed));
        s.Text(cx + (cw - s.Measure(label)) / 2, cy + 24, label, lit ? kSelText : kText);
    }
}

void PaintWindow(Surface &s, const PaintInput &in, const Window &w) {
    const Engine &e = *in.engine;
    const Rect &r = w.rect;
    const bool front = w.id == in.desktop->FrontId();
    FillRect(s, r.x, r.y, r.width, r.height, kPanel);
    s.Outline(SRect{r.x, r.y, r.width, r.height}, kEdge);
    FillRect(s, r.x + 1, r.y + 1, r.width - 2, kTitleHeight, kTitleBand);
    FillRect(s, r.x + 1, r.y + 1 + kTitleHeight, r.width - 2, 1, kEdge);
    const char *name = FolderName(e, w.place.folder, in.root, in.root_name);
    Folder(s, r.x + 6, r.y + 4, true, false);
    char trimmed[kLineBytes];
    s.Text(r.x + 20, r.y + 4, Trim(s, name, r.width - 20 - 20, trimmed, sizeof(trimmed)), front ? kText : kSub);
    CloseMark(s, r.x + r.width - 15, r.y + 4, front ? kSub : kDisabled);
    // 住所の行: 戻るボタンと場所
    const int ay = r.y + 2 + kTitleHeight;
    s.Sprite(r.x + 6, ay + 5, "arrow_l", w.depth ? kText : kDisabled);
    FillRect(s, r.x + 15, ay + 1, r.width - 2 - 14 - 4, kAddressHeight - 2, kField);
    char path[kLineBytes];
    if (w.place.folder == in.root) std::snprintf(path, sizeof(path), "%s", in.root_name);
    else std::snprintf(path, sizeof(path), "%s > %s", in.root_name, name);
    s.Text(r.x + 20, ay + 3, Trim(s, path, r.width - 2 - 14 - 4 - 10, trimmed, sizeof(trimmed)), kSub);
    // 中身
    u16 items[kChildren];
    const int count = static_cast<int>(FolderChildren(e, w.place.folder, in.root, items, kChildren));
    const bool icons = IsIcons(w, in.root);
    // 光らせる行: 右クリックのメニューが開いていればその対象、それ以外はカーソルの下。
    int hover = -1;
    if (in.context && in.context->open) {
        if (in.context->window == w.id)
            for (int i = 0; i < count; ++i)
                if (items[i] == in.context->item) hover = i;
    } else if (!in.modal && in.hover.id == w.id && in.hover.part == Part::Content) {
        hover = ItemAt(w, icons, in.cursor_x, in.cursor_y);
    }
    const Rect c = ContentRect(r);
    s.BeginClip(SRect{c.x, c.y, c.width, c.height});
    if (icons) Icons(s, in, w, items, count, hover);
    else Details(s, in, w, items, count, hover);
    s.EndClip();
    // 状態行: 件数と適用待ち
    const int sy = r.y + r.height - kStatusHeight;
    FillRect(s, r.x + 1, sy, r.width - 2, 1, kEdge);
    unsigned pending = 0;
    for (int i = 0; i < count; ++i) pending += e.View(items[i]).pending ? 1 : 0;
    char status[kLineBytes];
    if (pending) std::snprintf(status, sizeof(status), "%d 個の項目   %u 個が適用待ち", count, pending);
    else std::snprintf(status, sizeof(status), "%d 個の項目", count);
    s.Text(r.x + 7, sy + 3, Trim(s, status, r.width - 14, trimmed, sizeof(trimmed)), kSub);
    // カーソルが乗った端を青く
    if (in.hover.id == w.id && in.hover.part == Part::Edge) {
        if (in.hover.edges & EdgeLeft) FillRect(s, r.x, r.y, 1, r.height, kAccent);
        if (in.hover.edges & EdgeRight) FillRect(s, r.x + r.width - 1, r.y, 1, r.height, kAccent);
        if (in.hover.edges & EdgeTop) FillRect(s, r.x, r.y, r.width, 1, kAccent);
        if (in.hover.edges & EdgeBottom) FillRect(s, r.x, r.y + r.height - 1, r.width, 1, kAccent);
    }
}

void PaintTaskbar(Surface &s, const PaintInput &in, TaskbarLayout &layout) {
    const Engine &e = *in.engine;
    const Rect &b = kTaskbar;
    FillRect(s, b.x, b.y, b.width, b.height, kBar);
    FillRect(s, b.x, b.y, b.width, 1, kEdge);
    const int ty = b.y + 5; // 字面 9 を帯（上の線の下 17 画素）の中央に
    layout = {};
    int bx = b.x + 4;
    const int gw = s.Measure(in.root_name) + 12;
    FillRect(s, bx, b.y + 3, gw, b.height - 5, kTaskTint);
    s.Text(bx + 6, ty, in.root_name, kAccent);
    layout.buttons[layout.count++] = {0, {bx, b.y + 2, gw, b.height - 3}};
    bx += gw + 4;
    // 右側: 変更の数と R/L の案内（先に幅を決め、窓のボタンはその手前まで）
    char changed[24];
    const unsigned dirty = static_cast<unsigned>(e.DirtyCount());
    std::snprintf(changed, sizeof(changed), "%u変更", dirty);
    int right = b.x + b.width - 8;
    right -= s.Measure(changed);
    s.Text(right, ty, changed, dirty ? kPending : kSub);
    right -= 10;
    const int menu_w = s.Measure("メニュー"), ok_w = s.Measure("決定");
    right -= menu_w;
    s.Text(right, ty, "メニュー", kSub);
    right -= 15;
    s.Sprite(right, b.y + 4, "key.bar.l", kSub);
    right -= 6 + ok_w;
    s.Text(right, ty, "決定", kSub);
    right -= 15;
    s.Sprite(right, b.y + 4, "key.bar.r", kSub);
    const int limit = right - 6;
    // 窓のボタンは開いた順（ID の順）。前面に出しても並びは変えない。
    const Window *order[kWindowCapacity];
    const unsigned windows = in.desktop->Count();
    for (unsigned i = 0; i < windows; ++i) order[i] = &in.desktop->At(i);
    std::sort(order, order + windows, [](const Window *a, const Window *b) { return a->id < b->id; });
    for (unsigned i = 0; i < windows; ++i) {
        const Window &w = *order[i];
        const bool active = w.id == in.desktop->FrontId();
        char trimmed[kLineBytes];
        const auto name = Trim(s, FolderName(e, w.place.folder, in.root, in.root_name), 70, trimmed, sizeof(trimmed));
        const int bw = s.Measure(name) + 26;
        if (bx + bw > limit) break;
        if (active) {
            FillRect(s, bx, b.y + 3, bw, b.height - 5, kHover);
            FillRect(s, bx + 4, b.y + b.height - 3, bw - 8, 1, kAccent);
        }
        Folder(s, bx + 4, b.y + 6, true, active);
        s.Text(bx + 19, ty, name, active ? kSelText : kSub);
        layout.buttons[layout.count++] = {w.id, {bx, b.y + 2, bw, b.height - 3}};
        bx += bw + 3;
    }
}
// 右クリックのメニュー（第 4 節: 行 15、区切り 7、地 α245、縁は本文色 α90）。カーソルの下の行は白 α30。
void PaintContext(Surface &s, const PaintInput &in, const ContextMenu &m) {
    const Rect &r = m.rect;
    const u32 edge = WithAlpha(kText, 90);
    FillRect(s, r.x, r.y, r.width, r.height, WithAlpha(kPanel, 245));
    s.Outline(SRect{r.x, r.y, r.width, r.height}, edge);
    const int hover = m.EntryAt(in.cursor_x, in.cursor_y);
    for (unsigned i = 0; i < m.count; ++i) {
        const ContextEntry &e = m.entries[i];
        const int top = r.y + m.EntryTop(i);
        if (e.separator) FillRect(s, r.x + 6, top - kContextSeparator / 2 - 1, r.width - 12, 1, kEdge);
        const bool lit = static_cast<int>(i) == hover && e.enabled;
        if (lit) FillRect(s, r.x + 2, top, r.width - 4, kContextRow, kHover);
        const u32 ink = !e.enabled ? kDisabled : lit ? kSelText : kText;
        s.Text(r.x + 10, top + kTextDrop, e.label, ink);
        if (*e.hint) s.Text(r.x + r.width - 8 - s.Measure(e.hint), top + kTextDrop, e.hint, e.enabled ? kSub : kDisabled);
    }
}

// 説明の吹き出し（幅 150、本文は最大 4 行。画面の端では左・上へ反転）。
void PaintTooltip(Surface &s, const char *text, int x, int y) {
    constexpr int width = 150, line = 12;
    char lines[4][kLineBytes];
    bool truncated = false;
    const int n = Wrap(s, text, width - 12, lines, 4, &truncated);
    if (n <= 0) return;
    const int height = 6 + line * n + 3;
    int left = x + 10, top = y + 14;
    if (left + width > 400) left = std::max(0, x - width - 4);
    if (top + height > kTaskbar.y) top = std::max(0, y - height - 4);
    const u32 edge = WithAlpha(kText, 90);
    FillRect(s, left, top, width, height, WithAlpha(kPanel, 240));
    s.Outline(SRect{left, top, width, height}, edge);
    for (int i = 0; i < n; ++i) s.Text(left + 6, top + 4 + line * i, lines[i], kText);
}
} // namespace

std::size_t FolderChildren(const Engine &e, u16 place, u16 root, u16 *out, std::size_t capacity) {
    std::size_t n = e.Children(EngineFolder(place, root), out, capacity);
    const u16 settings = e.SettingsRoot();
    if (place == root && e.HasSettings() && n < capacity && !e.Hidden(settings)) out[n++] = settings;
    return n;
}

void Paint(Surface &s, const PaintInput &in, TaskbarLayout &taskbar) {
    for (unsigned i = 0; i < in.desktop->Count(); ++i) PaintWindow(s, in, in.desktop->At(i));
    PaintTaskbar(s, in, taskbar);
    if (in.context && in.context->open) PaintContext(s, in, *in.context);
    else if (in.tooltip && *in.tooltip) PaintTooltip(s, in.tooltip, in.cursor_x, in.cursor_y);
    // カーソル（Windows XP 風の形を自作した部品。2026-12-10 利用者の指定）。矢印は先が位置、
    // 端の上では向きに合わせた両向き矢印で、中心が位置（ui_shapes.py の CURSOR_HOTSPOTS と同じ値）。
    const char *cursor = "cursor.arrow";
    int hx = 0, hy = 0;
    if (in.hover.part == Part::Edge) {
        const auto e = in.hover.edges;
        const bool h = e & (EdgeLeft | EdgeRight), v = e & (EdgeTop | EdgeBottom);
        if (h && v) {
            const bool main = (e & EdgeLeft && e & EdgeTop) || (e & EdgeRight && e & EdgeBottom);
            cursor = main ? "cursor.nwse" : "cursor.nesw";
            hx = hy = 4;
        } else if (h) {
            cursor = "cursor.ew"; hx = 5; hy = 3;
        } else {
            cursor = "cursor.ns"; hx = 3; hy = 5;
        }
    }
    s.Sprite(in.cursor_x - hx, in.cursor_y - hy, cursor, 0xFFFFFFFFu);
}
} // namespace gohan::menu::desktop
