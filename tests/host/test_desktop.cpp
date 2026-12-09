// デスクトップ型メニューの窓の状態（menu/desktop_state）とカーソル（menu/pointer）の試験。
#include "menu/desktop_state.hpp"
#include "game/lyt/scissor_pane.hpp"
#include "ui/sfx/sfx.hpp"
#include "menu/desktop_layout.hpp"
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
    // 最小・最大。画面の外へ出せるが、横は kKeepVisible 画素、縦は題の行が残る
    CHECK((ClampMove({-50, -50, 10, 10}) == Rect{-50, 4 - kTitleHeight, kMinWidth, kMinHeight}));
    CHECK((ClampMove({-500, 0, 200, 100}).x == kKeepVisible - 200));
    CHECK((ClampMove({600, 300, 1000, 1000}) == Rect{kMaxWidth - kKeepVisible, kTaskbarTop - kTitleHeight, kMaxWidth, kMaxHeight}));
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
    CHECK(EdgesAt(r, 98, 100) == EdgeLeft && EdgesAt(r, 96, 100) == EdgeNone); // 窓の外側 3 画素も端
    // 大きさ変更: 反対の辺は動かない・最小と最大で止まる
    Desktop d;
    const u16 id = d.Open(kRoot, r);
    CHECK(d.Resize(id, r, EdgeRight, 30, 0) && (d.Find(id)->rect == Rect{100, 50, 230, 120}));
    CHECK(d.Resize(id, r, EdgeLeft, 500, 0) && (d.Find(id)->rect == Rect{300 - kMinWidth, 50, kMinWidth, 120}));
    CHECK(d.Resize(id, r, EdgeTop, 0, -500) && (d.Find(id)->rect == Rect{100, 4 - kTitleHeight, 200, 170 - (4 - kTitleHeight)}));
    CHECK(d.Resize(id, r, EdgeBottom, 0, 500) && d.Find(id)->rect.height == kMaxHeight);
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
    // 置いた瞬間は動かない・動いた向きに動く
    g.Step({0, true, 50, 50, false, false});
    CHECK(g.p.X() == 200 && g.p.Y() == 120);
    g.Step({0, true, 58, 54, false, false});
    CHECK(g.p.X() > 200 && g.p.Y() > 120);
    const int kept_x = g.p.X(), kept_y = g.p.Y();
    g.now += 300;
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0); // 長い接触はタップにしない
    // 指を置き直しても飛ばない
    g.Step({0, true, 300, 10, false, false});
    CHECK(g.p.X() == kept_x && g.p.Y() == kept_y);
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
    const int grab_x = g.p.X(), grab_y = g.p.Y();
    g.MoveBy(10, 5, true);
    g.MoveBy(5, 0, true);
    CHECK(g.p.X() > grab_x && g.p.Y() > grab_y); // 窓はカーソルと同じだけ動く
    CHECK(g.d.Find(id)->rect.x == r.x + g.p.X() - grab_x && g.d.Find(id)->rect.y == r.y + g.p.Y() - grab_y);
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

// 窓の中の配置: 詳細の行・アイコンの当たり、スクロールの上限、戻るボタン、タスクバー。
static void TestLayout() {
    Window w;
    w.rect = {52, 14, 250, 196};
    const Rect c = ContentRect(w.rect);
    CHECK(c.y == w.rect.y + kContentTop && c.y + c.height == w.rect.y + w.rect.height - kStatusHeight);
    // 詳細: 行の帯の中は番号、行の間（帯の外の 1 画素）と範囲の外は -1
    CHECK(ItemAt(w, false, 100, c.y + kRowsTop) == 0);
    CHECK(ItemAt(w, false, 100, c.y + kRowsTop + kRowHeight) == -1);
    CHECK(ItemAt(w, false, 100, c.y + kRowsTop + kRowPitch * 3 + 5) == 3);
    CHECK(ItemAt(w, false, 100, c.y - 1) == -1 && ItemAt(w, false, 10, c.y + 10) == -1);
    // スクロールした分だけずれる
    w.place.scroll = kRowPitch * 2;
    CHECK(ItemAt(w, false, 100, c.y + kRowsTop) == 2);
    w.place.scroll = 0;
    // 上限: 全部入るなら 0、入らなければ最後の行が見えるまで
    CHECK(MaxScroll(w, false, 3) == 0);
    CHECK(MaxScroll(w, false, 40) == ContentHeight(false, 40) - c.height && MaxScroll(w, false, 40) > 0);
    // アイコン: 4 列、1 段 38
    const int cw = IconColumnWidth(w.rect);
    CHECK(ItemAt(w, true, w.rect.x + 5 + cw + 2, c.y + kIconsTop + 5) == 1);
    CHECK(ItemAt(w, true, w.rect.x + 5 + 2, c.y + kIconsTop + kIconCell + 5) == kIconColumns);
    CHECK(ItemAt(w, true, w.rect.x + 5 + 2, c.y + 1) == -1);
    CHECK(MaxScroll(w, true, 7) == 0);
    // 項目の並ぶ範囲: 行の間の隙間は中、最後の行より下・最初の行より上は外
    CHECK(InItemArea(w, false, 100, c.y + kRowsTop + kRowHeight, 3) && ItemAt(w, false, 100, c.y + kRowsTop + kRowHeight) == -1);
    CHECK(!InItemArea(w, false, 100, c.y + kRowsTop + kRowPitch * 3, 3) && !InItemArea(w, false, 100, c.y, 3));
    CHECK(InItemArea(w, true, w.rect.x + 5 + 2, c.y + kIconsTop + kIconCell - 1, 7));  // アイコンの間
    CHECK(!InItemArea(w, true, w.rect.x + 5 + cw * 3 + 2, c.y + kIconsTop + kIconCell + 5, 7)); // 8 個目は無い
    // 戻るボタンは住所の行の左端
    CHECK(BackAt(w, w.rect.x + 6, w.rect.y + 2 + kTitleHeight + 7) && !BackAt(w, w.rect.x + 40, w.rect.y + 2 + kTitleHeight + 7));
    TaskbarLayout bar;
    bar.buttons[bar.count++] = {0, {8, 220, 40, 15}};
    bar.buttons[bar.count++] = {5, {52, 220, 60, 15}};
    CHECK(bar.At(10, 225) && bar.At(10, 225)->id == 0 && bar.At(60, 225)->id == 5 && !bar.At(200, 225));
}

// シザーのレジスタの値: 画面の矩形を、画像の向き（横は幅 - x、縦は 240 - y）にする。
static void TestScissor() {
    using gohan::game::lyt::detail::MakeScissor;
    // 上画面 (53, 47) から 248×149
    const auto w = MakeScissor(true, 400, {53, 47, 248, 149});
    CHECK(w.mode == 3 && w.position == ((400u - 301) << 16 | (240u - 196)) && w.end == ((400u - 53 - 1) << 16 | (240u - 47 - 1)));
    // 画面の外へはみ出す分は画面の端まで
    const auto c = MakeScissor(true, 400, {-10, -10, 30, 30});
    CHECK(c.position == ((400u - 20) << 16 | (240u - 20)) && c.end == (399u << 16 | 239u));
    // 外す時は方式 0、全部が外なら 1 画素も通さない
    CHECK(MakeScissor(false, 320, {0, 0, 10, 10}).mode == 0);
    const auto out = MakeScissor(true, 400, {500, 10, 20, 20});
    CHECK(out.mode == 3 && out.position == 0 && out.end == 0);
}

// 擦る音の粒: 遅いと鳴らさない。鳴らし始めは今すぐ、以後は粒の半分ごとに 2 つのチャンネルを交互。速いほど大きく高い。
static void TestGrains() {
    using gohan::ui::sfx::GrainClock;
    using gohan::ui::sfx::Grain;
    GrainClock clock;
    // 手ブレ: 一瞬だけ速さが出ても、ならすと小さいので鳴らさない
    CHECK(!clock.Step(30.0f, 900).play);
    CHECK(!clock.Step(0.5f, 916).play && !clock.Step(1.0f, 932).play);
    // 続けて動かすと鳴る
    Grain a;
    for (u32 t = 1000; t < 1100 && !a.play; t += 16) a = clock.Step(30.0f, t);
    CHECK(a.play && !a.hard && a.channel == 0);
    CHECK(!clock.Step(30.0f, 1110).play); // 半分の時間までは次を鳴らさない
    const u32 half = static_cast<u32>(GrainClock::GrainMs / a.speed / 2.0f);
    Grain b;
    for (u32 t = 1110; t < 1110 + half * 2 && !b.play; t += 16) b = clock.Step(30.0f, t);
    CHECK(b.play && b.channel == 1);
    Grain fast;
    for (u32 t = 2000; t < 3000 && !(fast.play && fast.hard); t += 16) fast = clock.Step(200.0f, t);
    CHECK(fast.play && fast.hard && fast.volume > a.volume && fast.speed > a.speed);
    CHECK(!clock.Step(0.0f, 5000).play);
}

// 加速: 揺れの幅の中は動かない。小さい（遅い）動きは小さく、大きい（速い）動きは大きく動く。
static void TestAcceleration() {
    const auto near = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
    CHECK(near(AccelerationFactor(0), kSlowestFactor) && near(AccelerationFactor(kSlowMmPerSecond), 1.0f));
    CHECK(near(AccelerationFactor(kFastMmPerSecond), 1.0f));
    CHECK(near(AccelerationFactor(kFastMmPerSecond * 4), kFastestFactor) && near(AccelerationFactor(1e6f), kFastestFactor));
    for (float v = 0; v < 400; v += 1) CHECK(AccelerationFactor(v + 1) + 1e-6f >= AccelerationFactor(v)); // 単調
    Rig g;
    g.p.Reset(200, 120);
    // 揺れ: 1 画素の行き来では動かない
    g.Step({0, true, 100, 100, false, false});
    for (int i = 0; i < 10; ++i) g.Step({0, true, 100 + (i & 1), 100 + ((i >> 1) & 1), false, false});
    CHECK(g.p.X() == 200 && g.p.Y() == 120);
    g.now += 300;
    g.Step({0, false, 0, 0, false, false});
    // 同じ 40 画素でも、ゆっくり（1 フレーム 2 画素）より一度に（1 フレーム 40 画素）の方が大きく動く
    g.p.Reset(100, 120);
    g.Step({0, true, 100, 100, false, false});
    for (int i = 1; i <= 20; ++i) g.Step({0, true, 100 + i * 2, 100, false, false});
    const int slow = g.p.X() - 100;
    g.now += 300;
    g.Step({0, false, 0, 0, false, false});
    g.p.Reset(100, 120);
    g.Step({0, true, 100, 100, false, false});
    g.Step({0, true, 140, 100, false, false});
    const int fast = g.p.X() - 100;
    CHECK(slow > 0 && fast * 2 > slow * 3);
    // とてもゆっくり（1 フレーム 2 画素を 100ms ごと＝約 4mm/s）は等倍より小さく動く
    g.now += 300;
    g.Step({0, false, 0, 0, false, false});
    g.p.Reset(100, 120);
    g.Step({0, true, 100, 100, false, false});
    for (int i = 1; i <= 20; ++i) {
        g.now += 84;
        g.Step({0, true, 100 + i * 2, 100, false, false});
    }
    const int crawl = g.p.X() - 100;
    CHECK(crawl > 0 && crawl < slow);
    // スライドパッド: 遊びの中は動かない。右に倒すと右へ、上に倒すと上へ。倒すほど速い
    g.now += 300;
    g.Step({0, false, 0, 0, false, false});
    g.p.Reset(200, 120);
    PointerInput still{}; still.slide_x = 0.1f;
    for (int i = 0; i < 5; ++i) g.Step(still);
    CHECK(g.p.X() == 200 && g.p.Speed() == 0.0f);
    PointerInput right{}; right.slide_x = 1.0f;
    for (int i = 0; i < 10; ++i) g.Step(right);
    const int full = g.p.X() - 200;
    CHECK(full > 20 && g.p.Speed() > 0.0f);
    g.Step({});
    g.p.Reset(200, 120);
    PointerInput half{}; half.slide_x = 0.5f; half.slide_y = 0.0f;
    for (int i = 0; i < 10; ++i) g.Step(half);
    CHECK(g.p.X() - 200 > 0 && g.p.X() - 200 < full);
    g.Step({});
    g.p.Reset(200, 120);
    PointerInput up{}; up.slide_y = 1.0f;
    for (int i = 0; i < 10; ++i) g.Step(up);
    CHECK(g.p.Y() < 120 && g.p.X() == 200);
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
    const int grab_x = g.p.X(), grab_y = g.p.Y();
    g.Step({0, true, 60, 55, false, false});
    CHECK(g.p.X() > grab_x && g.p.Y() > grab_y);
    CHECK(g.d.Find(id)->rect.x == r.x + g.p.X() - grab_x && g.d.Find(id)->rect.y == r.y + g.p.Y() - grab_y);
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0 && !g.p.Grabbing());
    // 間が空いた 2 回目はただの接触（タップ）
    g.MoveTo(r.x + 60, r.y + 60);
    g.Step({0, true, 50, 50, false, false});
    g.Step({0, false, 0, 0, false, false});
    g.now += kDoubleTapMilliseconds + 50;
    g.Step({0, true, 50, 50, false, false});
    CHECK(!g.p.Grabbing());
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1 && g.ev[0].kind == EventKind::Click);
    // 中身でのダブルタップは、2 回目の指を離してもクリックにしない（1 回目で開いた中の物を勢いで開かない）
    g.Step({0, true, 50, 50, false, false});
    CHECK(!g.p.Grabbing());
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0 && g.p.LastEdges().up);
    // クリックは押した物と同じ物の上で離した時だけ。物は呼び出し側が答える（ここでは 20 画素ごとの行と、場所の番号）。
    static int place = 0;
    g.p.SetTargetResolver([](void *, const Hit &hit, int, int y) -> u32 {
        return hit.part == Part::Content ? u32(place) << 16 | u32(y / 20 + 1) : 0;
    }, nullptr);
    // 押したまま別の行へ動いて離す → クリックにしない（ダブルタップ長押しでも R でも同じ）
    g.now += kDoubleTapMilliseconds + 50;
    g.MoveTo(r.x + 60, r.y + 60);
    g.Step({0, true, 50, 50, false, false});
    g.Step({0, false, 0, 0, false, false}); // タップ（クリック）
    g.Step({0, true, 50, 50, false, false}); // 直後 → 押したまま
    g.Step({0, true, 50, 70, false, false}); // 下の行へ
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0);
    g.MoveTo(r.x + 60, r.y + 60);
    g.Step({0, false, 0, 0, true, false});
    g.p.Warp(r.x + 60, r.y + 100);
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0);
    // 押したまま中身が変わった（戻った）→ 同じ位置でも物が違うのでクリックにしない
    g.p.Warp(r.x + 60, r.y + 60);
    g.Step({0, false, 0, 0, true, false});
    place = 1;
    CHECK(g.Step({0, false, 0, 0, false, false}) == 0);
    // 同じ物の上で押して離す → クリック
    g.Step({0, false, 0, 0, true, false});
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1 && g.ev[0].kind == EventKind::Click);
    // 物の無い所（0）はつかむ
    g.p.SetTargetResolver([](void *, const Hit &, int, int) -> u32 { return 0; }, nullptr);
    g.Step({0, false, 0, 0, true, false});
    CHECK(g.p.Grabbing());
    g.Step({0, false, 0, 0, false, false});
    g.p.SetTargetResolver(nullptr, nullptr);
    // 右クリックのメニューの上: 題の上でもつかまず、前にも出さず、離した所のクリック（当たりは空）だけ
    g.p.SetOverlay(true);
    g.MoveTo(r.x + 40, r.y + 8);
    g.Step({0, false, 0, 0, true, false});
    CHECK(!g.p.Grabbing());
    CHECK(g.Step({0, false, 0, 0, false, false}) == 1 && g.ev[0].kind == EventKind::Click && g.ev[0].hit.id == 0);
    CHECK(g.Step({0, false, 0, 0, false, true}) == 1 && g.ev[0].kind == EventKind::RightClick && g.ev[0].hit.id == 0);
    g.Step({0, false, 0, 0, false, false});
    g.p.SetOverlay(false);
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
    TestLayout();
    TestScissor();
    TestGrains();
    TestAcceleration();
    TestDoubleTapHold();
    TestKeep();
    std::printf(failures ? "test_desktop: %d failures\n" : "test_desktop: ok\n", failures);
    return failures ? 1 : 0;
}
