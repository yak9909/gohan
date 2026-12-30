// マップエディターの判断（盤面の座標・なぞった線・吸着・範囲・カーソル・色付け）。ゲームのメモリには触れない。
#include "features/map_editor/rules.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::features::map_editor::rules;

namespace {
bool HasCell(const Cell *cells, unsigned n, int x, int y) {
    for (unsigned i = 0; i < n; ++i) if (cells[i].x == x && cells[i].y == y) return true;
    return false;
}
const CursorCell *FindCursor(const CursorCell *cells, unsigned n, int x, int y) {
    for (unsigned i = 0; i < n; ++i) if (cells[i].cell.x == x && cells[i].cell.y == y) return &cells[i];
    return nullptr;
}
void Modes() {
    assert(Cycle(Mode::Place, false) == Mode::Pick && Cycle(Mode::Pick, true) == Mode::Place);
    assert(Cycle(Mode::Erase, true) == Mode::Select && Cycle(Mode::Select, false) == Mode::Erase);
    assert(StepRange(1, false) == 1 && StepRange(1, true) == 3 && StepRange(7, true) == 7 && StepRange(5, false) == 3);
    assert(RangeSide(5, Mode::Pick) == 1 && RangeSide(5, Mode::Place) == 5 && RangeSide(9, Mode::Erase) == 7);
}
void Views() {
    // 一番大きい見え方は 9×7、一番小さい見え方は村全体（外周の一部つき）
    auto v = MakeView({40, 40}, LevelCount - 1);
    assert(v.tile == 24 && v.cols == 9 && v.rows == 7 && v.left == 36 && v.top == 37);
    v = MakeView({40, 40}, 0);
    assert(v.tile == 2 && v.cols == 108 && v.rows == 84);
    for (int y = 0; y < TilesY; ++y) for (int x = 0; x < TilesX; ++x) {
        const auto w = MakeView({x, y}, 0);
        assert(w.Has(16, 16) && w.Has(95, 79)); // 木やアイテムのある所は、いつも全部入る
    }
    for (int level = 0; level < LevelCount; ++level) for (int y = 0; y < TilesY; ++y) for (int x = 0; x < TilesX; ++x) {
        const auto w = MakeView({x, y}, level);
        assert(w.Has(x, y) && w.left >= 0 && w.top >= 0 && w.left + w.cols <= TilesX && w.top + w.rows <= TilesY);
        assert(w.cols * w.tile == MapW && w.rows * w.tile == MapH);
    }
}
void Coordinates() {
    float fx, fy;
    const auto v = MakeView({14, 23}, LevelCount - 1); // 左上は (10, 20)
    TileCoord(v, MapX + 36, MapY + 60, fx, fy);
    assert(fx == 1.5f && fy == 2.5f);
    Cell c;
    assert(TouchTile(v, MapX, MapY, c) && c.x == 10 && c.y == 20);
    assert(TouchTile(v, MapX + MapW - 1, MapY + MapH - 1, c) && c.x == 18 && c.y == 26);
    assert(!TouchTile(v, MapX + MapW, MapY, c) && !TouchTile(v, MapX - 1, MapY, c) && !TouchTile(v, MapX, MapY + MapH, c));
}
void Traces() {
    Cell out[400];
    unsigned n = Trace(0.5f, 0.5f, 6.5f, 0.5f, out, 80);
    assert(n == 7);
    for (int i = 0; i < 7; ++i) assert(out[i].x == i && out[i].y == 0);
    n = Trace(6.5f, 3.5f, 0.5f, 3.5f, out, 80); // 逆向き
    assert(n == 7 && out[0].x == 6 && out[6].x == 0);
    // 角をちょうど通る斜めの線は、縦を先に進める（旧版と同じ）。
    n = Trace(0.5f, 0.5f, 2.5f, 2.5f, out, 80);
    assert(n == 5 && out[1] == (Cell{0, 1}) && out[2] == (Cell{1, 1}) && out[3] == (Cell{1, 2}) && out[4] == (Cell{2, 2}));
    // 1 フレームで盤面の外から外へ: 途中のマスを全部拾う。
    n = Trace(-0.5f, 3.5f, 7.5f, 3.5f, out, 80);
    assert(n == 9 && out[0].x == -1 && out[8].x == 7);
    for (int x = 0; x < 7; ++x) assert(HasCell(out, n, x, 3));
    // 斜めに速く: またぐマスが 4 近傍で繋がる。
    n = Trace(0.2f, 0.1f, 6.9f, 5.7f, out, 80);
    for (unsigned i = 1; i < n; ++i) {
        const int d = (out[i].x - out[i - 1].x) + (out[i].y - out[i - 1].y);
        assert(d == 1 || d == -1);
    }
    assert(out[n - 1] == (Cell{6, 5}));
    n = Trace(0.2f, 0.2f, 0.8f, 0.8f, out, 80);
    assert(n == 1);
    n = Trace(0.5f, 0.5f, 300.5f, 0.5f, out, 400); // 長い線は途中で止める
    assert(n == TraceSteps + 1 && out[TraceSteps].x == int(TraceSteps));
    n = Trace(0.5f, 0.5f, 6.5f, 0.5f, out, 3); // 器の大きさで止める
    assert(n == 3);
}
void Snaps() {
    const auto v = MakeView({14, 23}, LevelCount - 1);
    assert(GridAt(v, MapX + 11, MapY + 12) == (Cell{10, 21}) && GridAt(v, MapX + 12, MapY + 35) == (Cell{11, 21})); // 近い方の線
    assert(GridAt(v, 0, 0) == (Cell{10, 20}) && GridAt(v, 319, 239) == (Cell{19, 27}));                             // 地図の外は辺で止める
    Rect r;
    assert(RectFromGrid({2, 3}, {5, 6}, r) && r == (Rect{2, 3, 4, 5}));
    assert(RectFromGrid({5, 6}, {2, 3}, r) && r == (Rect{2, 3, 4, 5}));
    assert(!RectFromGrid({2, 3}, {2, 6}, r) && !RectFromGrid({2, 3}, {5, 3}, r));
    assert(CenterRange({13, 23}, 3) == (Rect{12, 22, 14, 24}) && CenterRange({13, 23}, 1) == (Rect{13, 23, 13, 23}));
    assert(Bounding({12, 22, 14, 24}, {13, 20, 15, 22}) == (Rect{12, 20, 15, 24}));
    assert(NearView({13, 23}, 9, 19) && NearView({13, 23}, 17, 27) && !NearView({13, 23}, 8, 20) && !NearView({13, 23}, 18, 20));
    assert(!NearView({3, 3}, -1, 0));
}
void Chips() {
    assert(Classify(0x80001234u, 0, false) == Chip::Buried);
    assert(Classify(0x00002001u, 29, false) == Chip::Yellow);
    assert(Classify(0x00000050u, CategoryRock, false) == Chip::Rock);
    assert(Classify(0x0000009Du, CategoryDesign, false) == Chip::Design);
    assert(Classify(0x00000010u, CategoryWeed, false) == Chip::Item && Classify(0x10u, CategoryClover, false) == Chip::Item);
    assert(Classify(0x00000010u, CategoryWilted, false) == Chip::Flower && Classify(0x10u, 12, true) == Chip::Flower);
    assert(Classify(0x00000010u, 3, false) == Chip::Fgobj);
    assert(IsEmpty(0x7FFE) && IsEmpty(0x80007FFEu) && !IsEmpty(0x1234));
    assert(PickValue(0x80001234u) == 0x1234 && PickValue(0x0000F234u) == 0x7234);
}
void Marks() {
    Cell out[Near * Near];
    unsigned n = MarkCells({13, 23}, out);
    assert(n == 32);
    assert(!HasCell(out, n, 13, 23) && !HasCell(out, n, 11, 21) && !HasCell(out, n, 15, 25) && !HasCell(out, n, 13, 21));
    assert(HasCell(out, n, 10, 20) && HasCell(out, n, 12, 22) && HasCell(out, n, 16, 26));
    n = MarkCells({110, 23}, out); // 村の右端を越えるマスは置かない
    for (unsigned i = 0; i < n; ++i) assert(out[i].x < TilesX);
    assert(n < 32);
}
void BoundsTest() {
    auto b = BoundsFromAcres(1, 1, 5, 4);
    assert(b.x0 == 16 && b.y0 == 16 && b.x1 == 95 && b.y1 == 79);
    b = BoundsFromAcres(1, 1, 7, 4); // エーカーの外
    assert(b.x0 == 0 && b.y0 == 0 && b.x1 == TilesX - 1 && b.y1 == TilesY - 1);
    b = BoundsFromAcres(3, 1, 2, 4);
    assert(b.x0 == 0 && b.x1 == TilesX - 1);
    b = BoundsFromAcres(1, 1, 5, 4);
    assert(Clamp(b, {5, 100}) == (Cell{16, 79}));
}
void Cursors() {
    CursorCell out[MaxCursor];
    View3D v;
    v.at = {13, 23}; v.mode = Mode::Erase; v.center = true; v.side = 3;
    unsigned n = CursorCells(v, out, MaxCursor);
    assert(n == 9 && FindCursor(out, n, 13, 23)->dims == 0 && FindCursor(out, n, 12, 22)->dims == 1);
    v.finger = true; v.finger_cell = {13, 23}; // 指と重なるマスは足さない
    n = CursorCells(v, out, MaxCursor);
    assert(n == 9 && out[0].cell == (Cell{13, 23}) && out[0].dims == 0);
    v.finger_cell = {10, 20};
    n = CursorCells(v, out, MaxCursor);
    assert(n == 10 && out[0].cell == (Cell{10, 20}));
    v.dragging = true; // 範囲を引いている間は指のマスを出さない
    n = CursorCells(v, out, MaxCursor);
    assert(n == 9 && !FindCursor(out, n, 10, 20));
    v.dragging = false; v.center = false;
    // 配置モードは名前のマスも出す（指と同じなら 1 つ）。
    v.mode = Mode::Place; v.name = true; v.name_cell = {11, 21};
    n = CursorCells(v, out, MaxCursor);
    assert(n == 2 && out[1].cell == (Cell{11, 21}));
    v.name_cell = v.finger_cell;
    assert(CursorCells(v, out, MaxCursor) == 1);
    v.mode = Mode::Erase; // 配置以外は名前のマスを出さない
    v.name_cell = {11, 21};
    assert(CursorCells(v, out, MaxCursor) == 1);
    // 範囲選択: 盤面の周りだけ（9×9 = 81）。指と同じマスは 1 つ。
    v.mode = Mode::Select; v.selection = true; v.selected = {0, 0, TilesX - 1, TilesY - 1}; v.finger = false;
    n = CursorCells(v, out, MaxCursor);
    assert(n == 81);
    v.finger = true;
    assert(CursorCells(v, out, MaxCursor) == 81);
    v.center = true; v.side = 7; // 実行範囲は選択と重なるので足さない
    assert(CursorCells(v, out, MaxCursor) == 81);
    assert(CursorCells(v, out, 10) == 10);
    assert(DesignDims(0) == 2 && DesignDims(1) == 3);
}
void Tints() {
    View3D v;
    v.at = {13, 23}; v.center = true; v.side = 3; v.mode = Mode::Place;
    assert(TintAt(v, 13, 23) == Tint::White && TintAt(v, 12, 22) == Tint::None);
    v.mode = Mode::Erase;
    assert(TintAt(v, 12, 22) == Tint::Red && TintAt(v, 11, 22) == Tint::None);
    v.mode = Mode::Pick; v.side = 1;
    assert(TintAt(v, 13, 23) == Tint::Blue && TintAt(v, 12, 22) == Tint::None);
    v.center = false; v.mode = Mode::Place; v.finger = true; v.finger_cell = {10, 20};
    assert(TintAt(v, 10, 20) == Tint::White);
    v.name = true; v.name_cell = {11, 21};
    assert(TintAt(v, 11, 21) == Tint::White);
    v.mode = Mode::Select; v.dragging = true; v.selection = true; v.selected = {14, 24, 15, 25};
    assert(TintAt(v, 10, 20) == Tint::None && TintAt(v, 11, 21) == Tint::None && TintAt(v, 15, 25) == Tint::Red);
    v.dragging = false;
    assert(TintAt(v, 10, 20) == Tint::Red);
    v.carrying = true; // 持ち上げている間は色を付けない
    assert(TintAt(v, 10, 20) == Tint::None && TintAt(v, 15, 25) == Tint::None);
}
void CarryRules() {
    // 指の動き → マスのずれ: 四捨五入、前のずれと 1 違う時は境目から 2/32 マス以内なら前のまま。
    assert(SnapAxis(0.0f, 20, 0) == 0 && SnapAxis(40.0f, 20, 0) == 2 && SnapAxis(-40.0f, 20, 0) == -2);
    assert(SnapAxis(11.0f, 20, 0) == 0);   // 0.55 マス: 境目 0.5 から 0.05 < 0.0625
    assert(SnapAxis(12.0f, 20, 0) == 1);   // 0.6 マス
    assert(SnapAxis(9.0f, 20, 1) == 1);    // 0.45 マス: 前が 1 なら残る
    assert(SnapAxis(8.0f, 20, 1) == 0);    // 0.4 マス
    assert(SnapAxis(3.0f, 2, 0) == 2 && SnapAxis(1.0f, 2, 0) == 0); // 1 マス 2 画素でも同じ
    assert(SnapAxis(31.0f, 20, 0) == 2);   // 2 違えば遊びは無い
    // 持ち上げている間のカーソルは行き先のうち盤面の周りだけ。
    View3D v;
    v.at = {13, 23}; v.center = true; v.side = 7; v.carrying = true;
    const Cell dest[3] = {{12, 22}, {9, 19}, {30, 40}};
    v.destinations = dest; v.destination_count = 3;
    CursorCell out[MaxCursor];
    const unsigned n = CursorCells(v, out, MaxCursor);
    assert(n == 2 && out[0].cell == (Cell{12, 22}) && out[1].cell == (Cell{9, 19}) && out[0].dims == 0);
    // 確定した範囲は印のマスだけ見せる（引いている途中は四角の全部）。
    SelectionMask mask;
    mask.Set(14, 24);
    View3D s;
    s.mode = Mode::Select; s.selection = true; s.selected = {14, 24, 15, 25}; s.mask = &mask;
    assert(s.ShownSelected(14, 24) && !s.ShownSelected(15, 25));
    s.dragging = true;
    assert(s.ShownSelected(15, 25));
}
} // namespace

int main() {
    Modes();
    Views();
    Coordinates();
    Traces();
    Snaps();
    Chips();
    Marks();
    BoundsTest();
    Cursors();
    Tints();
    CarryRules();
    std::puts("test_map_editor_rules: ok");
    return 0;
}
