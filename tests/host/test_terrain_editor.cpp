// 地形エディターの中身: 触れる所・選ぶ・替える・戻す・容量。
#include "features/terrain/editor_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::features::terrain;
using land::Target;
namespace {
land::Shape Plain(land::Tab tab) {
    land::Shape s;
    for (auto &e : s.edge) for (auto &c : e) c = 20;
    s.tab = tab;
    s.town = true;
    return s;
}
land::Assets Sample() {
    land::Assets a;
    for (int i = 0; i < 24; ++i) { a.shapes.push_back(Plain(i < 20 ? land::Tab::Grass : land::Tab::Pond)); a.bytes.push_back(8000); }
    a.shapes[23] = Plain(land::Tab::River);
    for (auto &c : a.shapes[23].edge[land::West]) c = 32; // どことも合わない
    a.bytes[22] = 80000;
    return a;
}
std::uint8_t Kind(std::uint16_t n) { return n == 5 ? 14 : 0; }
void TestHits() {
    assert((land::HitTest(10, 5, false) == Target{Target::Tab, 0}) && (land::HitTest(300, 20, false) == Target{Target::Tab, 4}));
    assert((land::HitTest(7, 31, false) == Target{Target::Cell, 0}) && (land::HitTest(202, 198, false) == Target{Target::Cell, 41}));
    assert((land::HitTest(225, 40, false) == Target{Target::Choice, 0}) && (land::HitTest(290, 190, false).kind == Target::Choice));
    assert(land::HitTest(304, 43, false).kind == Target::Up && land::HitTest(304, 187, false).kind == Target::Down && land::HitTest(304, 100, false).kind == Target::Rail);
    assert(land::HitTest(60, 224, false).kind == Target::Cancel && land::HitTest(260, 224, false).kind == Target::Decide && !land::HitTest(160, 224, false).kind);
    assert(land::HitTest(97, 145, true).kind == Target::AskCancel && land::HitTest(223, 145, true).kind == Target::AskDecide && !land::HitTest(10, 5, true).kind);
    for (int y = 0; y < 240; ++y) for (int x = 0; x < 320; ++x) { // どこに触れても番号が範囲の中
        const auto t = land::HitTest(x, y, false);
        assert(t.kind != Target::Cell || (t.index >= 0 && t.index < 42));
        assert(t.kind != Target::Choice || (t.index >= 0 && t.index < 8));
        assert(t.kind != Target::Tab || (t.index >= 0 && t.index < 5));
    }
}
void TestSession() {
    const auto assets = Sample();
    Session s;
    s.Begin(land::Map{}, assets);
    assert(!s.Changed() && s.Cell() == int(land::At(3, 3)) && s.LastRow() == 8 && s.Number(0) == 0); // つながる 23 個 = 12 行
    assert(s.Put(4) && !s.Put(4) && s.Changed() && s.Now()[land::At(3, 3)] == 4);
    s.Move(5, 0);
    assert(s.Cell() == int(land::At(6, 3)) && s.Put(7));
    s.Move(0, -9);
    assert(s.Cell() == int(land::At(6, 0)));
    land::View v;
    s.Fill(v);
    assert(v.changed == (std::uint64_t(1) << land::At(3, 3) | std::uint64_t(1) << land::At(6, 3)) && v.decide && v.chosen == 0);
    assert(s.Undo() && s.Cell() == int(land::At(6, 3)) && s.Now()[land::At(6, 3)] == 0); // 戻した所を選ぶ
    assert(s.Undo() && !s.Undo() && !s.Changed());
    s.Put(3);
    s.Put(9);
    assert(s.UndoAll() && !s.Changed() && !s.UndoAll());
    // 一覧
    s.Scroll(99);
    assert(s.Row() == 8 && s.Number(6) == 22 && s.Number(7) == -1);
    s.Fill(v);
    assert(v.row == 8 && v.knob.total == 12 && v.knob.Last() == 8 && v.items[7].number == -1 && !v.decide);
    s.Turn(-1);
    assert(s.Current() == land::Tab::Coast && s.Number(0) == -1 && s.Next() == -1);
    s.Turn(1);
    s.Turn(1);
    s.Show(land::Tab::River);
    s.Fill(v);
    assert(v.items[0].number == 23 && s.Next() == -1); // 合わない物も選べる。A で送る時だけ飛ばす
    assert(s.Put(23) && s.Undo());
    s.Show(land::Tab::Fit);
    assert(s.Next() == 1);
}
void TestAsks() {
    const auto assets = Sample();
    Session s;
    s.Begin(land::Map{}, assets);
    s.Select(int(land::SideCell));
    assert(s.Asks(5, Kind) == land::SeaSide && !s.Asks(6, Kind));
    s.Agree();
    assert(!s.Asks(5, Kind)); // 同じ区画では 1 回だけ
    s.Select(0);
    assert(!s.Asks(5, Kind));
}
void TestKnob() {
    const gohan::game::lyt::ScrollKnob none{4, 4}, knob{12, 4};
    assert(!none.Shown() && !none.Last() && !none.Holds(0, 0) && none.RowAt(10) == 0);
    const auto near = [](float a, float b) { return a - b < .01f && b - a < .01f; };
    assert(near(knob.Centre(0) + knob.Core / 2, knob.End) && near(knob.Centre(8) - knob.Core / 2, -knob.End));
    for (int row = 0; row <= 8; ++row) assert(near(knob.RowAt(knob.Centre(float(row))), float(row)));
    assert(knob.RowAt(500) == 0 && knob.RowAt(-500) == 8 && knob.Holds(50, 0) && !knob.Holds(-50, 0));
}
void TestHold() {
    const Target tab{Target::Tab, 1}, up{Target::Up, 0};
    Hold h;
    h.Begin(tab);
    assert(!h.Step(tab) && h.inside && !h.Step({Target::Tab, 2}) && !h.inside && !h.Step(tab) && h.inside); // 外れて、戻る
    h.Begin(up);
    assert(h.Step(up) && !h.again);
    int fired = 0;
    for (int i = 0; i < 17; ++i) fired += h.Step(up);
    assert(fired == 3 && h.again); // 11・14・17 フレーム目
    assert(!h.Step({}) && h.Step(up) && !h.again);
    h.Begin({});
    assert(!h.Step({}) && !h.inside);
}
void TestPercent() {
    const auto assets = Sample();
    Session s;
    s.Begin(land::Map{}, assets);
    const auto before = s.Percent();
    assert(before > 0 && before < 30);
    for (int i = 0; i < 20; ++i) { s.Select(i); s.Put(22); }
    land::View v;
    s.Fill(v);
    assert(v.percent > 100 && !v.decide);
}
} // namespace
int main() {
    TestHits(); TestSession(); TestAsks(); TestKnob(); TestHold(); TestPercent();
    std::puts("terrain_editor OK");
}
