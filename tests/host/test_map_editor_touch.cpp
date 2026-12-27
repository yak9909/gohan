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
    void Erase(int x, int y) override {
        erased.push_back({x, y});
        if (x >= 0 && y >= 0 && x < rules::TilesX && y < rules::TilesY) At(x, y) = rules::EmptyItem;
    }
    std::vector<Cell> put;
    void Put(int x, int y, std::uint32_t value) override { put.push_back({x, y}); At(x, y) = value; }
    bool list = false; Cell list_cell{-1, -1}; unsigned list_opens = 0, list_closes = 0;
    void OpenList(int x, int y) override { if (!list) { list = true; list_cell = {x, y}; ++list_opens; } }
    bool ListBusy() override { return list; }
    void CloseList() override { if (list) { list = false; ++list_closes; } }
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
    t.Step(In(Mode::Select, true, Px(1), Py(1)), w); // 範囲の中で押す
    assert(t.State() == Touch::Kind::SelPendIn);
    t.Step(In(Mode::Select, false), w); // 離した: 押したマスを基準に一覧
    assert(t.Selected(VX + 1, VY + 1) && w.list && w.list_cell == (Cell{VX + 1, VY + 1}) && !t.CenterShown());
    w.CloseList();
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
    assert(t.Frame(VX, VY, a, b, markers) && markers && a == (Cell{VX + 2, VY + 2}) && b == (Cell{VX + 4, VY + 4}));
    t.Step(In(Mode::Select, true, Px(5), Py(4)), w); // 格子線 1 本動いた
    assert(w.pitched.size() == 1);
    t.Step(In(Mode::Select, true, Px(4), Py(4)), w);
    assert(w.pitched.size() == 2);
    t.Step(In(Mode::Select, false), w);
    assert(t.ShownSelection(r) && r == (rules::Rect{VX + 2, VY + 2, VX + 3, VY + 3}) && w.sounds.back() == sound::SelectOn);
    assert(t.Frame(VX, VY, a, b, markers) && !markers && b == (Cell{VX + 4, VY + 4}));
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
    assert(w.list); // 離したので一覧
    t.LeaveSelect(w);
    assert(!t.ShownSelection(r) && !w.list);
}
bool Has(const std::vector<std::uint32_t> &v, std::uint32_t id) {
    for (auto x : v) if (x == id) return true;
    return false;
}
// A で真ん中の 3×3 を選び、離して一覧を出してから閉じる（範囲 VX+2..VX+4, VY+2..VY+4）。
void SelectCenter(Touch &t, Fake &w, int vx = VX) {
    t.Center(Mode::Select, vx, VY, 3, true, true, w);
    t.Center(Mode::Select, vx, VY, 3, false, false, w);
    assert(w.list && w.list_cell == (Cell{vx + 3, VY + 3}));
    w.CloseList();
}
void AReleaseOpensList() {
    Fake w; Touch t;
    SelectCenter(t, w);
    assert(w.list_opens == 1 && t.Selected(VX + 2, VY + 2) && t.Selected(VX + 4, VY + 4));
}
void ListBlocksTouch() {
    Fake w; Touch t;
    SelectCenter(t, w);
    w.list = true;
    t.Step(In(Mode::Select, true, Px(0), Py(0)), w); // 一覧が出ている間はゲームが使う
    assert(!t.Selected(VX, VY) && t.Selected(VX + 2, VY + 2) && w.sounds.back() == sound::SelectOn);
    w.list = false;
    t.Step(In(Mode::Select, true, Px(0), Py(0)), w); // 閉じても、その指を離すまでは使わない
    assert(t.Selected(VX + 2, VY + 2));
    t.Step(In(Mode::Select, false), w);
    t.Step(In(Mode::Select, true, Px(0), Py(0)), w); // 新しい指: 範囲の外を押したので選択を解く
    assert(!t.Selected(VX + 2, VY + 2) && w.sounds.back() == sound::SelectOff);
    t.Step(In(Mode::Select, false), w);
    // 一覧を窓の外（モード一覧の上）のタッチで閉じた指は、閉じた後もモード一覧へ渡さない。
    w.list = true;
    auto in = In(Mode::Select, true, 20, 80); in.list = true;
    t.Step(in, w);
    w.list = false;
    t.Step(in, w);
    int x, y;
    assert(!t.ListHeld(x, y));
    t.Step(In(Mode::Select, false), w);
    t.Step(in, w); // 新しい指はモード一覧へ
    assert(t.ListHeld(x, y));
}
void LiftMoveDrop() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x50;
    w.At(VX + 3, VY + 3) = 0x80002001u; // 旗ごと運ぶ
    SelectCenter(t, w);
    t.Step(In(Mode::Select, true, Px(3), Py(3)), w); // 範囲の中を押す
    assert(t.State() == Touch::Kind::SelPendIn);
    t.Step(In(Mode::Select, true, Px(3) + 40, Py(3)), w); // 24 画素以上動いた: 移動で持ち上げる（2 マス右）
    assert(t.State() == Touch::Kind::CarryDrag && t.Moving() && t.CarriedItems().size() == 2);
    assert(Has(w.sounds, sound::PickUp) && Has(w.pitched, sound::CarryStep) && !t.CenterShown());
    int ox, oy;
    t.CarryOffset(VX, VY, ox, oy);
    assert(ox == 2 && oy == 0);
    rules::Cell a, b; bool markers;
    assert(t.Frame(VX, VY, a, b, markers) && a == (Cell{VX + 4, VY + 2})); // 枠も行き先へ
    t.Step(In(Mode::Select, false), w); // 離した: 置く
    assert(w.sounds.back() == sound::Put && t.Carrying() == Touch::Carry::None);
    assert(rules::IsEmpty(w.At(VX + 2, VY + 2)) && rules::IsEmpty(w.At(VX + 3, VY + 3)));
    assert(w.At(VX + 4, VY + 2) == 0x50 && w.At(VX + 5, VY + 3) == 0x80002001u);
    // 選択も行き先へ: 着いたマスと空きのマスは選び、行き先に元からあった物は選ばない。
    assert(t.Selected(VX + 4, VY + 2) && t.Selected(VX + 5, VY + 3) && t.Selected(VX + 6, VY + 4) && !t.Selected(VX + 2, VY + 2));
    assert(t.ItemLook(VX + 4, VY + 2) == Touch::Look::Dropped);
    for (int f = 0; f < 5; ++f) t.Step(In(Mode::Select, false), w);
    assert(t.ItemLook(VX + 4, VY + 2) == Touch::Look::Selected);
}
void LiftKeepsUncarried() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x50;
    w.At(VX + 5, VY + 2) = 0x60; // 行き先に元からある物（運ばない）
    SelectCenter(t, w);
    t.RunListAction(3, VX, VY, w);
    t.Center(Mode::Select, VX + 1, VY, 3, true, true, w); // 1 マス右へ
    assert(w.At(VX + 3, VY + 2) == 0x50 && w.At(VX + 5, VY + 2) == 0x60);
    assert(t.Selected(VX + 3, VY + 2) && t.Selected(VX + 4, VY + 3) && !t.Selected(VX + 5, VY + 2));
}
void ArmedCopyWithA() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x80002001u; // 複製でも埋没の旗ごと運ぶ
    SelectCenter(t, w);
    t.RunListAction(0, VX, VY, w); // 複製: 浮かべて待つ
    assert(t.Carrying() == Touch::Carry::CopyArmed && w.sounds.back() == sound::PickUp);
    t.Center(Mode::Select, VX + 1, VY + 1, 3, true, true, w); // 盤面を動かしてから A: その分ずらして置く
    assert(t.Carrying() == Touch::Carry::None && w.sounds.back() == sound::Put);
    assert(w.At(VX + 2, VY + 2) == 0x80002001u && w.At(VX + 3, VY + 3) == 0x80002001u); // 元は残る
}
void ArmedMoveByTouch() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x50;
    SelectCenter(t, w);
    t.RunListAction(3, VX, VY, w); // 移動: 浮かべて待つ
    assert(t.Carrying() == Touch::Carry::MoveArmed);
    t.Step(In(Mode::Select, true, Px(0), Py(0)), w); // 盤面の中の次のタッチで動かす（範囲の外でもよい）
    assert(t.State() == Touch::Kind::CarryDrag && t.Carrying() == Touch::Carry::Move);
    t.Step(In(Mode::Select, true, Px(0), Py(1)), w);
    t.Step(In(Mode::Select, false), w);
    assert(rules::IsEmpty(w.At(VX + 2, VY + 2)) && w.At(VX + 2, VY + 3) == 0x50);
}
void ArmedCancelOutside() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x50;
    SelectCenter(t, w);
    t.RunListAction(3, VX, VY, w);
    t.Step(In(Mode::Select, true, 5, 5), w); // 盤面の外: 取り消し
    assert(t.Carrying() == Touch::Carry::None && w.sounds.back() == sound::Invalid && w.At(VX + 2, VY + 2) == 0x50 && w.put.empty());
}
void NotPlaceable() {
    Fake w; Touch t;
    w.At(3, VY + 3) = 0x50;
    t.Center(Mode::Select, 0, VY, 1, true, true, w); // 1×1（村の左端の近く）
    t.Center(Mode::Select, 0, VY, 1, false, false, w);
    w.CloseList();
    t.RunListAction(3, 0, VY, w);
    t.Center(Mode::Select, -4, VY, 1, true, true, w); // 村の外へ: 置けないので元へ戻す
    assert(w.sounds.back() == sound::Invalid && w.At(3, VY + 3) == 0x50 && w.put.empty() && t.Carrying() == Touch::Carry::None);
}
void ListActions() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x50;
    SelectCenter(t, w);
    t.RunListAction(1, VX, VY, w); // 削除: 選択のマスを全部
    assert(w.erased.size() == 9 && rules::IsEmpty(w.At(VX + 2, VY + 2)));
    const unsigned strokes = w.strokes;
    t.RunListAction(2, VX, VY, w); // 埋める: 知らせは 1 回
    assert(w.placed.size() == 9 && w.strokes == strokes + 1);
    t.RunListAction(4, VX, VY, w); // やめる
    assert(t.Carrying() == Touch::Carry::None);
    t.RunListAction(0, VX, VY, w); // 写す物が無い: 持ち上げない
    assert(t.Carrying() == Touch::Carry::None);
}
void LeaveSelectClears() {
    Fake w; Touch t;
    w.At(VX + 2, VY + 2) = 0x50;
    SelectCenter(t, w);
    t.RunListAction(3, VX, VY, w);
    w.list = true;
    const auto sounds = w.sounds.size();
    t.LeaveSelect(w); // 音を出さずに一覧を閉じ、運ぶのをやめ、選択を解く
    assert(!w.list && t.Carrying() == Touch::Carry::None && !t.Selected(VX + 2, VY + 2) && w.sounds.size() == sounds);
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
    AReleaseOpensList();
    ListBlocksTouch();
    LiftMoveDrop();
    LiftKeepsUncarried();
    ArmedCopyWithA();
    ArmedMoveByTouch();
    ArmedCancelOutside();
    NotPlaceable();
    ListActions();
    LeaveSelectClears();
    std::puts("test_map_editor_touch: ok");
    return 0;
}
