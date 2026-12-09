// デスクトップ型メニューの窓の状態（menu/desktop_state）とカーソル（menu/pointer）の試験。
#include "menu/desktop_state.hpp"
#include "menu/pointer.hpp"
#include <cstdio>

using namespace gohan::menu;
using namespace gohan::menu::desktop;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
constexpr u16 kRoot = 1, kPlayer = 2, kWallet = 3, kGone = 99;
bool Valid(u16 folder) { return folder != kGone; }

// カーソルを (x, y) へ動かす: 下画面で置いて、移動量 ÷ 1.25 だけ動かして離す。
struct Rig {
    Desktop d;
    Pointer p;
    u32 now = 1000;
    PointerEvent ev[Pointer::kMaxEvents];
    unsigned Step(PointerInput in) {
        in.now = now;
        now += 16;
        return p.Step(in, d, ev);
    }
    void MoveBy(int dx, int dy, bool r = false) {
        Step({0, true, 100, 100, r, false});
        Step({0, true, 100 + dx, 100 + dy, r, false});
        now += 300; // タップにしない
        Step({0, false, 0, 0, r, false});
    }
    void MoveTo(int x, int y, bool r = false) {
        // 倍率で割り切れる分は下画面で動かし、残り（奇数の端数）は位置合わせで置く。
        const int dx = static_cast<int>((x - p.X()) / kCursorGain), dy = static_cast<int>((y - p.Y()) / kCursorGain);
        if (dx || dy) MoveBy(dx, dy, r);
        p.Warp(x, y);
    }
    unsigned ClickR() {
        Step({0, false, 0, 0, true, false});
        return Step({0, false, 0, 0, false, false});
    }
};
} // namespace

static void TestWindows() {
    Desktop d;
    CHECK(d.Limit() == kDefaultLimit);
    const u16 a = d.Open(kRoot, kRootRect);
    CHECK(a && d.Count() == 1 && d.FrontId() == a);
    const u16 b = d.Open(kRoot, kRootRect); // 同じ位置 → ずらす
    CHECK(b && b != a && d.Count() == 2 && d.FrontId() == b);
    CHECK(d.Find(b)->rect.x == kRootRect.x + kNextOffset && d.Find(b)->rect.y == kRootRect.y + kNextOffset);
    CHECK(d.Open(kPlayer, kFolderRect) == 0); // 上限 2
    CHECK(d.Front(a) && d.FrontId() == a && d.At(0).id == b);
    // 履歴
    CHECK(d.Navigate(a, kPlayer) && d.Find(a)->place.folder == kPlayer && d.Find(a)->depth == 1);
    CHECK(d.SetScroll(a, 5) && d.Navigate(a, kWallet));
    CHECK(d.Back(a) && d.Find(a)->place.folder == kPlayer && d.Find(a)->place.scroll == 5);
    CHECK(d.Back(a) && d.Find(a)->place.folder == kRoot && !d.Back(a));
    // 進む: 戻った順の逆にたどる。新しく進むと「進む」は消える
    CHECK(d.Forward(a) && d.Find(a)->place.folder == kPlayer && d.Find(a)->place.scroll == 5);
    CHECK(d.Forward(a) && d.Find(a)->place.folder == kWallet && !d.Forward(a));
    CHECK(d.Back(a) && d.Find(a)->forward_depth == 1);
    CHECK(d.Navigate(a, kRoot) && d.Find(a)->forward_depth == 0 && !d.Forward(a));
    for (u16 i = 0; i < 20; ++i) d.Navigate(a, static_cast<u16>(10 + i)); // 深さの上限
    CHECK(d.Find(a)->depth == kHistoryDepth);
    CHECK(d.Close(b) && d.Count() == 1 && !d.Find(b) && !d.Close(b));
    d.SetLimit(99);
    CHECK(d.Limit() == kWindowCapacity);
    d.SetLimit(0);
    CHECK(d.Limit() == 1);
}

static void TestGeometry() {
    // 最小・最大・作業領域
    CHECK((ClampMove({-50, -50, 10, 10}) == Rect{kWorkArea.x, kWorkArea.y, kMinWidth, kMinHeight}));
    CHECK((ClampMove({300, 200, 1000, 1000}) == kWorkArea));
    const Rect r{100, 50, 200, 120};
    // 辺と角の判定
    CHECK(EdgesAt(r, 100, 100) == EdgeLeft);
    CHECK(EdgesAt(r, 299, 100) == EdgeRight);
    CHECK(EdgesAt(r, 200, 50) == EdgeTop);
    CHECK(EdgesAt(r, 200, 169) == EdgeBottom);
    CHECK(EdgesAt(r, 103, 53) == (EdgeLeft | EdgeTop));       // 角は辺より広い
    CHECK(EdgesAt(r, 296, 166) == (EdgeRight | EdgeBottom));
    CHECK(EdgesAt(r, 101, 167) == (EdgeLeft | EdgeBottom));
    CHECK(EdgesAt(r, 298, 51) == (EdgeRight | EdgeTop));
    CHECK(EdgesAt(r, 200, 100) == EdgeNone && EdgesAt(r, 0, 0) == EdgeNone);
    // 大きさ変更: 反対の辺は動かない・最小で止まる・作業領域で止まる
    Desktop d;
    const u16 id = d.Open(kRoot, r);
    CHECK(d.Resize(id, r, EdgeRight, 30, 0) && (d.Find(id)->rect == Rect{100, 50, 230, 120}));
    CHECK(d.Resize(id, r, EdgeLeft, 500, 0) && (d.Find(id)->rect == Rect{300 - kMinWidth, 50, kMinWidth, 120}));
    CHECK(d.Resize(id, r, EdgeTop, 0, -500) && (d.Find(id)->rect == Rect{100, kWorkArea.y, 200, 170 - kWorkArea.y}));
    CHECK(d.Resize(id, r, EdgeBottom, 0, 500) && d.Find(id)->rect.y + d.Find(id)->rect.height == kWorkArea.y + kWorkArea.height);
    CHECK(d.Resize(id, r, EdgeLeft | EdgeTop, -10, -10) && (d.Find(id)->rect == Rect{90, 40, 210, 130}));
    CHECK(!d.Resize(id, r, EdgeNone, 5, 5));
    // 当たり: × は端より内側、題、中身、背景
    const Rect cur = d.Find(id)->rect;
    CHECK(d.HitTest(cur.x + cur.width - 4 - kCloseSize + 2, cur.y + 4).part == Part::Close);
    CHECK(d.HitTest(cur.x + 40, cur.y + 8).part == Part::Title);
    CHECK(d.HitTest(cur.x + 40, cur.y + 60).part == Part::Content);
    CHECK(d.HitTest(cur.x + 1, cur.y + 60).part == Part::Edge);
    CHECK(d.HitTest(2, 2).part == Part::Background && d.HitTest(2, 2).id == 0);
}

static void TestPointer() {
    Rig g;
    g.p.Reset(200, 120);
    // 置いた瞬間は動かない・差分の倍率だけ動く
    g.Step({0, true, 50, 50, false, false});
    CHECK(g.p.X() == 200 && g.p.Y() == 120);
    g.Step({0, true, 58, 54, false, false});
    CHECK(g.p.X() == 200 + static_cast<int>(8 * kCursorGain) && g.p.Y() == 120 + static_cast<int>(4 * kCursorGain));
    g.now += 300;
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0); // 長い接触はタップにしない
    // 指を置き直しても飛ばない
    g.Step({0, true, 300, 10, false, false});
    CHECK(g.p.X() == 200 + static_cast<int>(8 * kCursorGain) && g.p.Y() == 120 + static_cast<int>(4 * kCursorGain));
    g.Step({0, true, 300, 10, false, false});
    g.now += 300;
    g.Step({0, false, 0, 0, false, false});
    // 画面の端で止まる
    g.MoveBy(-1000, -1000);
    CHECK(g.p.X() == 0 && g.p.Y() == 0);
    g.MoveBy(1000, 1000);
    CHECK(g.p.X() == kScreenWidth - 1 && g.p.Y() == kScreenHeight - 1);

    // 窓の上でクリック・タップ・二重の決定
    const u16 id = g.d.Open(kRoot, kRootRect);
    g.MoveTo(kRootRect.x + 60, kRootRect.y + 60);
    CHECK(g.p.X() == kRootRect.x + 60 && g.p.Y() == kRootRect.y + 60);
    CHECK(g.ClickR() == 1 && g.ev[0].kind == EventKind::Click && g.ev[0].hit.id == id && g.ev[0].hit.part == Part::Content);
    // タップ（短く・動かない）
    g.Step({0, true, 10, 10, false, false});
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1 && g.ev[0].kind == EventKind::Click);
    // R を押している間のタップは数えない（R の離しで 1 回だけ）
    g.Step({0, false, 0, 0, true, false});
    g.Step({0, true, 10, 10, true, false});
    CHECK(g.Step({0, false, 0, 0, true, false}) == 0);
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1);
    // 押した所と違う所で離したら何もしない
    g.Step({0, false, 0, 0, true, false});
    g.MoveTo(2, 2, true);
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0);
    // L は押した瞬間の対象で右クリック
    g.MoveTo(kRootRect.x + 60, kRootRect.y + 60);
    CHECK(g.Step({0, false, 0, 0, false, true}) == 1 && g.ev[0].kind == EventKind::RightClick && g.ev[0].hit.id == id);
    g.Step({0, false, 0, 0, false, false});
    // ×: 押して同じ所で離すと閉じる出来事
    const Rect r = g.d.Find(id)->rect;
    g.MoveTo(r.x + r.width - 4 - kCloseSize + 4, r.y + 6);
    CHECK(g.p.Hover(g.d).part == Part::Close);
    CHECK(g.ClickR() == 1 && g.ev[0].kind == EventKind::Close && g.ev[0].hit.id == id);

    // 題をつかんで移動（指を離しても R の間は続く）
    g.MoveTo(r.x + 40, r.y + 8);
    g.Step({0, false, 0, 0, true, false});
    CHECK(g.p.Grabbing());
    g.MoveBy(10, 5, true); // カーソルは 10, 5 の倍率分動く
    g.MoveBy(5, 0, true);  // さらに 5 の倍率分
    CHECK(g.d.Find(id)->rect.x == r.x + static_cast<int>(15 * kCursorGain) &&
          g.d.Find(id)->rect.y == r.y + static_cast<int>(5 * kCursorGain));
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0 && !g.p.Grabbing()); // つかみの確定はクリックにしない

    // 右の端をつかんで大きさ変更、ホバーは端
    const Rect r2 = g.d.Find(id)->rect;
    g.MoveTo(r2.x + r2.width - 1, r2.y + 60);
    CHECK(g.p.Hover(g.d).part == Part::Edge && g.p.Hover(g.d).edges == EdgeRight);
    g.Step({0, false, 0, 0, true, false});
    g.MoveBy(-200, 0, true);
    CHECK(g.d.Find(id)->rect.width == kMinWidth && g.d.Find(id)->rect.x == r2.x); // 最小で止まり、左は動かない
    CHECK(g.p.Hover(g.d).edges == EdgeRight); // つかんでいる間は端のまま
    g.Step({0, false, 0, 0, false, false});

    // 後ろの窓を押すと前に出る（中身にもそのまま作用する）
    const u16 b = g.d.Open(kPlayer, {200, 100, 190, 110});
    CHECK(g.d.FrontId() == b);
    const Rect ra = g.d.Find(id)->rect;
    g.MoveTo(ra.x + 20, ra.y + 50);
    CHECK(g.ClickR() == 1 && g.ev[0].hit.id == id && g.d.FrontId() == id);
}

// ダブルタップ長押し: 2 回目の指は R を押したままと同じ（題をつかんで動かし、離すと確定）。
static void TestDoubleTapHold() {
    Rig g;
    const u16 id = g.d.Open(kRoot, kRootRect);
    const Rect r = g.d.Find(id)->rect;
    g.MoveTo(r.x + 40, r.y + 8);
    g.Step({0, true, 50, 50, false, false});
    g.Step({0, false, 0, 0, false, false}); // タップ（題なのでクリックは出ない）
    g.Step({0, true, 50, 50, false, false});
    CHECK(g.p.Grabbing());
    g.Step({0, true, 60, 55, false, false}); // カーソルは 10, 5 の倍率分動く
    CHECK(g.d.Find(id)->rect.x == r.x + static_cast<int>(10 * kCursorGain) &&
          g.d.Find(id)->rect.y == r.y + static_cast<int>(5 * kCursorGain));
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0 && !g.p.Grabbing());
    // 間が空いた 2 回目はただの接触（タップ）
    g.MoveTo(r.x + 60, r.y + 60);
    g.Step({0, true, 50, 50, false, false});
    g.Step({0, false, 0, 0, false, false});
    g.now += kDoubleTapMilliseconds + 50;
    g.Step({0, true, 50, 50, false, false});
    CHECK(!g.p.Grabbing());
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1 && g.ev[0].kind == EventKind::Click);
    // 中身でのダブルタップは、2 回目の指を離した時にもう一度クリック
    g.Step({0, true, 50, 50, false, false});
    CHECK(!g.p.Grabbing());
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1 && g.ev[0].kind == EventKind::Click);
}

static void TestKeep() {
    Desktop d;
    const u16 a = d.Open(kRoot, kRootRect);
    d.Navigate(a, kPlayer);
    const u16 b = d.Open(kWallet, {10, 10, 200, 120});
    d.Resize(b, d.Find(b)->rect, EdgeRight, 40, 0);
    // 100 回閉じて開き直しても同じ
    for (int i = 0; i < 100; ++i) {
        const Snapshot s = d.Save();
        Desktop again;
        CHECK(again.Restore(s, Valid, kRoot));
        d = again;
    }
    CHECK(d.Count() == 2 && d.FrontId() == b && d.Find(a)->place.folder == kPlayer && d.Find(a)->depth == 1);
    CHECK(d.Find(b)->rect.width == 240);
    const u16 c = d.Open(kRoot, kRootRect);
    CHECK(c == 0); // 上限
    d.Close(a);
    CHECK(d.Open(kRoot, kRootRect) > b); // ID は使い回さない

    // 壊れた写しの補正: 無い場所は履歴の親へ、無ければ root。矩形は補正。重複 ID は捨てる。
    Snapshot bad;
    bad.count = 3;
    bad.windows[0].id = 7;
    bad.windows[0].place = {kGone, 0};
    bad.windows[0].history[0] = {kPlayer, 3};
    bad.windows[0].depth = 1;
    bad.windows[0].rect = {-100, 500, 5, 5};
    bad.windows[1].id = 8;
    bad.windows[1].place = {kGone, 0};
    bad.windows[1].rect = kRootRect;
    bad.windows[2].id = 8; // 重複
    bad.windows[2].place = {kRoot, 0};
    Desktop r;
    r.SetLimit(3);
    CHECK(r.Restore(bad, Valid, kRoot));
    CHECK(r.Count() == 2);
    CHECK(r.Find(7)->place.folder == kPlayer && r.Find(7)->place.scroll == 3 && r.Find(7)->depth == 0);
    CHECK((r.Find(7)->rect == ClampMove({-100, 500, 5, 5})));
    CHECK(r.Find(8)->place.folder == kRoot);
    CHECK(r.Open(kRoot, kRootRect) > 8);
    // 上限より多い写しは前面側を残す
    Desktop small;
    small.SetLimit(1);
    CHECK(small.Restore(d.Save(), Valid, kRoot) && small.Count() == 1 && small.FrontId() == d.FrontId());
    Snapshot overflow;
    overflow.count = kWindowCapacity + 1;
    CHECK(!small.Restore(overflow, Valid, kRoot));
}

int main() {
    TestWindows();
    TestGeometry();
    TestPointer();
    TestDoubleTapHold();
    TestKeep();
    std::printf(failures ? "test_desktop: %d failures\n" : "test_desktop: ok\n", failures);
    return failures ? 1 : 0;
}
