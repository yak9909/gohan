#include "menu/desktop_state.hpp"
#include <algorithm>

namespace gohan::menu::desktop {
namespace {
constexpr int Right(const Rect &r) { return r.x + r.width; }
constexpr int Bottom(const Rect &r) { return r.y + r.height; }
} // namespace

Rect ClampSize(Rect rect) {
    rect.width = std::clamp(rect.width, kMinWidth, kMaxWidth);
    rect.height = std::clamp(rect.height, kMinHeight, kMaxHeight);
    return rect;
}

// 窓は画面の外へ出してよい。ただし横は kKeepVisible 画素を画面に残し、
// 縦は題の行の下の方が画面の上端より下・タスクバーより上に残る（カーソルでつかみ直せる）。
Rect ClampMove(Rect rect) {
    rect = ClampSize(rect);
    rect.x = std::clamp(rect.x, kKeepVisible - rect.width, kMaxWidth - kKeepVisible);
    rect.y = std::clamp(rect.y, 4 - kTitleHeight, kTaskbarTop - kTitleHeight);
    return rect;
}

// 角は辺より広く取り、先に判定する。窓の外側 kEdgeOutside 画素までは端。それより外は EdgeNone。
std::uint8_t EdgesAt(const Rect &rect, int x, int y) {
    const Rect outer{rect.x - kEdgeOutside, rect.y - kEdgeOutside, rect.width + 2 * kEdgeOutside,
                     rect.height + 2 * kEdgeOutside};
    if (!outer.Contains(x, y))
        return EdgeNone;
    const int l = x - rect.x, r = Right(rect) - 1 - x, t = y - rect.y, b = Bottom(rect) - 1 - y;
    const bool cl = l < kCornerSize, cr = r < kCornerSize, ct = t < kCornerSize, cb = b < kCornerSize;
    if ((cl || cr) && (ct || cb))
        return static_cast<std::uint8_t>((cl ? EdgeLeft : EdgeRight) | (ct ? EdgeTop : EdgeBottom));
    std::uint8_t edges = EdgeNone;
    if (l < kEdgeWidth) edges |= EdgeLeft;
    else if (r < kEdgeWidth) edges |= EdgeRight;
    if (t < kEdgeWidth) edges |= EdgeTop;
    else if (b < kEdgeWidth) edges |= EdgeBottom;
    return edges;
}

void Desktop::SetLimit(unsigned limit) { limit_ = std::clamp(limit, 1u, kWindowCapacity); }

int Desktop::IndexOf(u16 id) const {
    if (!id) return -1;
    for (unsigned i = 0; i < count_; ++i)
        if (windows_[i].id == id) return static_cast<int>(i);
    return -1;
}

const Window *Desktop::Find(u16 id) const {
    const int i = IndexOf(id);
    return i < 0 ? nullptr : &windows_[i];
}

u16 Desktop::Open(u16 folder, Rect rect) {
    if (count_ >= limit_ || folder == kNoItem)
        return 0;
    rect = ClampMove(rect);
    if (count_) { // 前面の窓と同じ位置なら、ずらして重なりが分かるようにする
        const Rect &front = windows_[count_ - 1].rect;
        if (front.x == rect.x && front.y == rect.y) {
            Rect moved = ClampMove({rect.x + kNextOffset, rect.y + kNextOffset, rect.width, rect.height});
            if (moved.x == front.x && moved.y == front.y)
                moved = ClampMove({rect.x - kNextOffset, rect.y - kNextOffset, rect.width, rect.height});
            rect = moved;
        }
    }
    Window &w = windows_[count_++];
    w = Window{};
    w.id = next_id_;
    next_id_ = static_cast<u16>(next_id_ == 0xFFFF ? 1 : next_id_ + 1);
    w.place = {folder, 0};
    w.rect = rect;
    return w.id;
}

bool Desktop::Close(u16 id) {
    const int i = IndexOf(id);
    if (i < 0) return false;
    for (unsigned j = static_cast<unsigned>(i); j + 1 < count_; ++j) windows_[j] = windows_[j + 1];
    windows_[--count_] = Window{};
    return true;
}

bool Desktop::Front(u16 id) {
    const int i = IndexOf(id);
    if (i < 0) return false;
    const Window w = windows_[i];
    for (unsigned j = static_cast<unsigned>(i); j + 1 < count_; ++j) windows_[j] = windows_[j + 1];
    windows_[count_ - 1] = w;
    return true;
}

bool Desktop::Navigate(u16 id, u16 folder) {
    const int i = IndexOf(id);
    if (i < 0 || folder == kNoItem) return false;
    Window &w = windows_[i];
    if (w.place.folder == folder) return false;
    if (w.depth == kHistoryDepth) { // いちばん古い履歴を捨てる
        for (unsigned j = 0; j + 1 < kHistoryDepth; ++j) w.history[j] = w.history[j + 1];
        --w.depth;
    }
    w.history[w.depth++] = w.place;
    w.place = {folder, 0};
    for (auto &p : w.forward) p = Place{}; // 新しく進んだら「進む」は消える
    w.forward_depth = 0;
    return true;
}

namespace {
void Push(Place *stack, std::uint8_t &depth, const Place &place) {
    if (depth == kHistoryDepth) {
        for (unsigned j = 0; j + 1 < kHistoryDepth; ++j) stack[j] = stack[j + 1];
        --depth;
    }
    stack[depth++] = place;
}
} // namespace

bool Desktop::Back(u16 id) {
    const int i = IndexOf(id);
    if (i < 0 || !windows_[i].depth) return false;
    Window &w = windows_[i];
    Push(w.forward, w.forward_depth, w.place);
    w.place = w.history[--w.depth];
    w.history[w.depth] = Place{};
    return true;
}

bool Desktop::Forward(u16 id) {
    const int i = IndexOf(id);
    if (i < 0 || !windows_[i].forward_depth) return false;
    Window &w = windows_[i];
    Push(w.history, w.depth, w.place);
    w.place = w.forward[--w.forward_depth];
    w.forward[w.forward_depth] = Place{};
    return true;
}

bool Desktop::SetScroll(u16 id, u16 scroll) {
    const int i = IndexOf(id);
    if (i < 0) return false;
    windows_[i].place.scroll = scroll;
    return true;
}

bool Desktop::MoveTo(u16 id, int x, int y) {
    const int i = IndexOf(id);
    if (i < 0) return false;
    Rect &r = windows_[i].rect;
    r = ClampMove({x, y, r.width, r.height});
    return true;
}

bool Desktop::Resize(u16 id, Rect start, std::uint8_t edges, int dx, int dy) {
    const int i = IndexOf(id);
    if (i < 0 || !edges) return false;
    start = ClampMove(start);
    int left = start.x, top = start.y, right = Right(start), bottom = Bottom(start);
    // 反対側の辺は動かさない。最小・最大の大きさで止める（画面の外へ広げてもよい）。
    if (edges & EdgeLeft) left = std::clamp(left + dx, right - kMaxWidth, right - kMinWidth);
    if (edges & EdgeRight) right = std::clamp(right + dx, left + kMinWidth, left + kMaxWidth);
    if (edges & EdgeTop) top = std::clamp(top + dy, std::max(bottom - kMaxHeight, 4 - kTitleHeight), bottom - kMinHeight);
    if (edges & EdgeBottom) bottom = std::clamp(bottom + dy, top + kMinHeight, top + kMaxHeight);
    windows_[i].rect = {left, top, right - left, bottom - top};
    return true;
}

Hit Desktop::HitTest(int x, int y) const {
    for (unsigned order = count_; order-- > 0;) {
        const Window &w = windows_[order];
        // × は右上の角の当たりより先に見る（角を広げても押せるように）。
        const int cx = Right(w.rect) - 4 - kCloseSize, cy = w.rect.y + 2;
        if (x >= cx && x < cx + kCloseSize && y >= cy && y < cy + kCloseSize)
            return {w.id, Part::Close, EdgeNone};
        if (const auto edges = EdgesAt(w.rect, x, y)) // 窓の少し外も端（中より先に見る）
            return {w.id, Part::Edge, edges};
        if (!w.rect.Contains(x, y))
            continue;
        if (y < w.rect.y + kTitleHeight + 1)
            return {w.id, Part::Title, EdgeNone};
        return {w.id, Part::Content, EdgeNone};
    }
    return {};
}

Snapshot Desktop::Save() const {
    Snapshot s;
    for (unsigned i = 0; i < count_; ++i) s.windows[i] = windows_[i];
    s.count = count_;
    s.next_id = next_id_;
    return s;
}

bool Desktop::Restore(const Snapshot &snapshot, bool (*folder_ok)(u16), u16 root) {
    if (snapshot.count > kWindowCapacity || !folder_ok)
        return false;
    // 上限より多ければ前面側を残す。
    const unsigned keep = std::min(snapshot.count, limit_);
    const unsigned first = snapshot.count - keep;
    Window restored[kWindowCapacity]{};
    unsigned n = 0;
    u16 next = snapshot.next_id ? snapshot.next_id : 1;
    for (unsigned i = first; i < snapshot.count; ++i) {
        Window w = snapshot.windows[i];
        bool duplicate = !w.id;
        for (unsigned j = 0; j < n; ++j) duplicate |= restored[j].id == w.id;
        if (duplicate)
            continue;
        // 履歴は有効な場所だけ残す。
        Window clean = w;
        clean.depth = 0;
        for (unsigned j = 0; j < std::min<unsigned>(w.depth, kHistoryDepth); ++j)
            if (w.history[j].folder != kNoItem && folder_ok(w.history[j].folder))
                clean.history[clean.depth++] = w.history[j];
        for (unsigned j = clean.depth; j < kHistoryDepth; ++j) clean.history[j] = Place{};
        clean.forward_depth = 0;
        for (unsigned j = 0; j < std::min<unsigned>(w.forward_depth, kHistoryDepth); ++j)
            if (w.forward[j].folder != kNoItem && folder_ok(w.forward[j].folder))
                clean.forward[clean.forward_depth++] = w.forward[j];
        for (unsigned j = clean.forward_depth; j < kHistoryDepth; ++j) clean.forward[j] = Place{};
        // 場所が無効なら、いちばん近い有効な親（履歴の上）か root へ戻す。
        if (clean.place.folder == kNoItem || !folder_ok(clean.place.folder)) {
            if (clean.depth) clean.place = clean.history[--clean.depth], clean.history[clean.depth] = Place{};
            else clean.place = {root, 0};
        }
        clean.rect = ClampMove(clean.rect);
        restored[n++] = clean;
        if (clean.id >= next) next = static_cast<u16>(clean.id == 0xFFFF ? 1 : clean.id + 1);
    }
    for (unsigned i = 0; i < kWindowCapacity; ++i) windows_[i] = i < n ? restored[i] : Window{};
    count_ = n;
    next_id_ = next;
    return true;
}
} // namespace gohan::menu::desktop
