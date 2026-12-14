// マップエディターのタッチと A の流れ。ゲームの代わりに村のマスを持つ偽物を使う。
#include "features/map_editor/touch.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace gohan::features::map_editor;
using rules::Cell;
using rules::Mode;

namespace {
struct Fake final : World {
    std::uint32_t items[rules::TilesX * rules::TilesY];
    std::vector<Cell> placed, erased, picked;
    std::vector<std::uint32_t> sounds, pitched;
    unsigned strokes = 0, hides = 0;
    bool name = false; Cell name_cell{}; bool name_point = false;
    Fake() { for (auto &v : items) v = rules::EmptyItem; }
    std::uint32_t &At(int x, int y) { return items[y * rules::TilesX + x]; }
    bool Item(int x, int y, std::uint32_t &v) override {
        if (x < 0 || y < 0 || x >= rules::TilesX || y >= rules::TilesY) return false;
        v = At(x, y); return true;
    }
    void BeginStroke() override { ++strokes; }
    void Place(int x, int y) override { placed.push_back({x, y}); }
    void Erase(int x, int y) override { erased.push_back({x, y}); }
    void Pick(int x, int y) override { picked.push_back({x, y}); }
    void ShowNameAtPoint(int x, int y, int, int) override {
        std::uint32_t v;
        if (Item(x, y, v) && !rules::IsEmpty(v)) { name = true; name_cell = {x, y}; name_point = true; } else HideName();
    }
    void ShowName(int x, int y) override {
        std::uint32_t v;
        if (Item(x, y, v) && !rules::IsEmpty(v)) { name = true; name_cell = {x, y}; name_point = false; } else HideName();
    }
    void HideName() override { name = false; ++hides; }
    void Sound(std::uint32_t id) override { sounds.push_back(id); }
    void PitchedSound(std::uint32_t id, float) override { pitched.push_back(id); }
};
constexpr int VX = 10, VY = 20;
int Px(int i) { return 100 + 20 * i; } // 盤面のマス i の中心の画素（盤面の中心が画面の中心）
int Py(int j) { return 60 + 20 * j; }
Touch::Input In(Mode m, bool down, int px = 0, int py = 0) {
    Touch::Input in;
    in.mode = m; in.vx = VX; in.vy = VY; in.down = down; in.px = px; in.py = py;
    return in;
}
bool Has(const std::vector<Cell> &v, int x, int y) {
    for (auto c : v) if (c.x == x && c.y == y) return true;
    return false;
}

void FastPaint() {
    Fake w; Touch t;
    t.Step(In(Mode::Place, true, Px(0), Py(3)), w);
    t.Step(In(Mode::Place, true, Px(6), Py(3)), w); // 1 フレームで盤面の端から端
    assert(w.placed.size() == 7);
    for (int i = 0; i < 7; ++i) assert(Has(w.placed, VX + i, VY + 3));
    assert(w.strokes == 1);
    t.Step(In(Mode::Place, true, Px(6), Py(3)), w); // 同じマスは置き直さない
    assert(w.placed.size() == 7);
    t.Step(In(Mode::Place, false), w);
    t.Step(In(Mode::Place, true, Px(1), Py(1)), w);
    assert(w.strokes == 2); // タッチごとに知らせを 1 回に戻す
}
void HoldPick() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x2001;
    t.Step(In(Mode::Place, true, Px(2), Py(2)), w);
    assert(t.State() == Touch::Kind::Hold && w.name && w.name_point && w.placed.empty());
    int px, py;
    for (int f = 2; f <= 14; ++f) {
        t.Step(In(Mode::Place, true, Px(2), Py(2)), w);
        const float p = t.Progress(px, py);
        assert(f < 6 ? p < 0 : p >= 0 && p < 1);
        assert(w.picked.empty());
    }
    t.Step(In(Mode::Place, true, Px(2), Py(2)), w); // 15 フレーム目
    assert(w.picked.size() == 1 && w.picked[0].x == VX + 2 && t.Progress(px, py) < 0 && t.State() == Touch::Kind::Ignore);
}
void HoldThenPaint() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x2001;
    t.Step(In(Mode::Place, true, Px(2), Py(2)), w);
    t.Step(In(Mode::Place, true, Px(4), Py(2)), w); // 長押しのマスを出た: なぞった先に置く（長押しのマスには置かない）
    assert(t.State() == Touch::Kind::Paint && !Has(w.placed, VX + 2, VY + 2));
    assert(Has(w.placed, VX + 3, VY + 2) && Has(w.placed, VX + 4, VY + 2) && w.placed.size() == 2);
}
void HoldSlop() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x2001;
    t.Step(In(Mode::Place, true, Px(2) - 9, Py(2) - 9), w);
    t.Step(In(Mode::Place, true, Px(2) + 9, Py(2) + 9), w); // 同じマスの中で 24 以上動いた: 長押しだけやめる
    assert(t.State() == Touch::Kind::Ignore && w.placed.empty());
    for (int f = 0; f < 20; ++f) t.Step(In(Mode::Place, true, Px(2) + 9, Py(2) + 9), w);
    assert(w.picked.empty());
}
void EraseAndPick() {
    Fake w; Touch t;
    t.Step(In(Mode::Erase, true, Px(0), Py(0)), w);
    t.Step(In(Mode::Erase, true, Px(0), Py(4)), w);
    assert(w.erased.size() == 5 && !w.name);
    t.Step(In(Mode::Erase, false), w);
    w.At(VX + 1, VY + 1) = 0x50;
    t.Step(In(Mode::Pick, true, Px(1), Py(1)), w);
    assert(w.name && w.picked.empty());
    t.Step(In(Mode::Pick, true, Px(3), Py(1)), w);
    t.Step(In(Mode::Pick, false), w); // 離したマスでスポイト
    assert(w.picked.size() == 1 && w.picked[0].x == VX + 3 && !w.name);
}
void OutsideAndBusy() {
    Fake w; Touch t;
    t.Step(In(Mode::Place, true, 10, 10), w); // 盤面の外
    t.Step(In(Mode::Place, true, Px(3), Py(3)), w);
    assert(w.placed.empty() && t.State() == Touch::Kind::Ignore);
    t.Step(In(Mode::Place, false), w);
    auto in = In(Mode::Place, true, Px(3), Py(3));
    in.busy = true; // 出入りのアニメの途中は押していない扱い
    t.Step(in, w);
    assert(w.placed.empty() && t.CenterShown());
}
void ListStroke() {
    Fake w; Touch t;
    auto in = In(Mode::Place, true, 20, 80);
    in.list = true;
    t.Step(in, w);
    int x, y;
    assert(t.ListHeld(x, y) && x == 20 && w.placed.empty() && t.CenterShown());
    in.px = Px(3); in.py = Py(3); in.list = false; // 盤面へ動かしても一覧が受け持つ
    t.Step(in, w);
    assert(t.ListHeld(x, y) && x == Px(3) && w.placed.empty());
    t.Step(In(Mode::Place, false), w);
    assert(!t.ListHeld(x, y));
    // 盤面で始まった指は、一覧の上を通っても盤面の指。
    t.Step(In(Mode::Place, true, Px(3), Py(3)), w);
    in = In(Mode::Place, true, 20, 80); in.list = true;
    t.Step(in, w);
    assert(!t.ListHeld(x, y) && w.placed.size() >= 1);
}
void SelectTapAndDrag() {
    Fake w; Touch t;
    w.At(VX + 1, VY + 1) = 0x50;
    t.Step(In(Mode::Select, true, Px(1), Py(1)), w);
    t.Step(In(Mode::Select, false), w); // タップ: そのマスだけ、物なら名前も
    rules::Rect r;
    assert(t.ShownSelection(r) && r == (rules::Rect{VX + 1, VY + 1, VX + 1, VY + 1}));
    assert(w.sounds.back() == sound::SelectOn && w.name && !w.name_point);
    t.Step(In(Mode::Select, true, Px(1), Py(1)), w); // 範囲の中で押す（一覧は後の段）
    assert(t.State() == Touch::Kind::SelPendIn);
    t.Step(In(Mode::Select, false), w);
    assert(t.Selected(VX + 1, VY + 1));
    t.Step(In(Mode::Select, true, Px(3), Py(1)), w); // 範囲の外で押す: 前の選択を解く
    assert(!t.Selected(VX + 1, VY + 1) && w.sounds.back() == sound::SelectOff);
    t.Step(In(Mode::Select, false), w);
    // 引く
    w.sounds.clear();
    t.Step(In(Mode::Select, true, Px(1), Py(1)), w);
    t.Step(In(Mode::Select, true, Px(4), Py(4)), w);
    // 前のタップで選んだマスの外を押したので解除の音、マスを出たので引き始めの音。
    assert(t.Dragging() && w.sounds.size() == 2 && w.sounds[0] == sound::SelectOff && w.sounds[1] == sound::RangeStart);
    rules::Cell a, b; bool markers;
    assert(t.Frame(a, b, markers) && markers && a == (Cell{VX + 2, VY + 2}) && b == (Cell{VX + 4, VY + 4}));
    t.Step(In(Mode::Select, true, Px(5), Py(4)), w); // 格子線 1 本動いた
    assert(w.pitched.size() == 1);
    t.Step(In(Mode::Select, true, Px(4), Py(4)), w);
    assert(w.pitched.size() == 2);
    t.Step(In(Mode::Select, false), w);
    assert(t.ShownSelection(r) && r == (rules::Rect{VX + 2, VY + 2, VX + 3, VY + 3}) && w.sounds.back() == sound::SelectOn);
    assert(t.Frame(a, b, markers) && !markers && b == (Cell{VX + 4, VY + 4}));
    // 幅 0 で離すと何も選ばない
    t.Step(In(Mode::Select, true, Px(5), Py(5)), w);
    t.Step(In(Mode::Select, true, Px(5), Py(7) - 9), w); // 縦にだけ動かした: 横の格子線が同じ
    assert(t.Dragging());
    t.Step(In(Mode::Select, false), w);
    assert(!t.ShownSelection(r));
    // 盤面の外で押す: 名前を隠し選択を解く
    t.Step(In(Mode::Select, true, Px(1), Py(1)), w);
    t.Step(In(Mode::Select, false), w);
    t.Step(In(Mode::Select, true, 5, 5), w);
    assert(!t.Selected(VX + 1, VY + 1) && !w.name && w.sounds.back() == sound::SelectOff);
}
void CenterA() {
    Fake w; Touch t;
    t.Center(Mode::Place, VX, VY, 3, true, true, w);
    assert(w.placed.size() == 9 && w.strokes == 1);
    t.Center(Mode::Erase, VX, VY, 5, true, true, w);
    assert(w.erased.size() == 25);
    t.Center(Mode::Pick, VX, VY, 5, true, true, w); // スポイトは真ん中だけ
    assert(w.picked.size() == 1 && w.picked[0].x == VX + 3 && w.picked[0].y == VY + 3);
    t.Step(In(Mode::Place, true, Px(0), Py(0)), w); // 触れている間は A を受けない
    t.Center(Mode::Place, VX, VY, 3, true, true, w);
    assert(w.placed.size() == 10);
    t.Step(In(Mode::Place, false), w);
    // 範囲選択: A で範囲を選び、押したまま盤面を動かすと広げる。
    t.Center(Mode::Select, VX, VY, 3, true, true, w);
    rules::Rect r;
    assert(t.ShownSelection(r) && r == (rules::Rect{VX + 2, VY + 2, VX + 4, VY + 4}) && w.sounds.back() == sound::SelectOn);
    t.Center(Mode::Select, VX + 2, VY, 3, false, true, w);
    assert(t.ShownSelection(r) && r == (rules::Rect{VX + 2, VY + 2, VX + 6, VY + 4}) && w.pitched.size() == 1);
    t.Center(Mode::Select, VX + 2, VY, 3, false, true, w); // 変わらなければ鳴らさない
    assert(w.pitched.size() == 1);
    t.Center(Mode::Select, VX + 3, VY, 3, false, false, w); // 離した: もう広げない
    assert(t.ShownSelection(r) && r.x1 == VX + 6);
    t.LeaveSelect();
    assert(!t.ShownSelection(r));
}
void Cancels() {
    // メニューを開いた（指を取り上げられた）: スポイトも選択も確定しない。離すまでその指は使わない。
    Fake w; Touch t;
    w.At(VX + 1, VY + 1) = 0x50;
    t.Step(In(Mode::Pick, true, Px(1), Py(1)), w);
    auto in = In(Mode::Pick, false);
    in.cancel = true;
    t.Step(in, w);
    assert(w.picked.empty() && !w.name && t.CenterShown());
    t.Step(In(Mode::Pick, true, Px(1), Py(1)), w); // まだ離していない
    assert(t.State() == Touch::Kind::None && t.CenterShown());
    t.Step(In(Mode::Pick, false), w);
    t.Step(In(Mode::Pick, true, Px(1), Py(1)), w); // 離してから押し直した
    assert(t.State() == Touch::Kind::Pick);
    t.Step(In(Mode::Pick, false), w);
    assert(w.picked.size() == 1);
    // 範囲を引いている途中で盤面が出入りを始めた: 選択を確定しない。
    t.Step(In(Mode::Select, true, Px(1), Py(1)), w);
    t.Step(In(Mode::Select, true, Px(4), Py(4)), w);
    in = In(Mode::Select, true, Px(4), Py(4));
    in.busy = true;
    w.sounds.clear();
    t.Step(in, w);
    rules::Rect r;
    assert(!t.ShownSelection(r) && w.sounds.empty());
    // モードを替えた: 前のモードのなぞりを続けない。
    t.Step(In(Mode::Place, false), w);
    t.Step(In(Mode::Place, false), w);
    t.Step(In(Mode::Place, true, Px(0), Py(3)), w);
    const auto placed = w.placed.size();
    t.Cancel(w);
    t.Step(In(Mode::Erase, true, Px(6), Py(3)), w);
    assert(w.placed.size() == placed && w.erased.empty());
}
} // namespace

int main() {
    FastPaint();
    HoldPick();
    HoldThenPaint();
    HoldSlop();
    EraseAndPick();
    OutsideAndBusy();
    ListStroke();
    SelectTapAndDrag();
    CenterA();
    Cancels();
    std::puts("test_map_editor_touch: ok");
    return 0;
}
