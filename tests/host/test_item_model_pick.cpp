// モデルの割り当ての表と、上画面に出す見本の見せ方・回し方・左下の文の分け方。
#include "features/item_model/assignments.hpp"
#include "features/item_model/turner.hpp"
#include "game/model_preview.hpp"
#include "game/turn_panel_text.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace gohan;
using features::item_model::Assignments;
namespace {
void TestAssignments() {
    Assignments a;
    assert(a.Set(0x3359, "星のスコップ.bcres") && a.Set(0x28F6, "gas mask.BCRES"));
    assert(a.Text() == "3359 星のスコップ.bcres\n28F6 gas mask.BCRES\n");
    assert(Assignments::Parse(a.Text()).All() == a.All());
    assert(a.Set(0x3359, "b.bcres") && a.All().size() == 2 && *a.Find(0x3359) == "b.bcres"); // 入れ替え
    assert(a.Remove(0x3359) && !a.Remove(0x3359) && !a.Find(0x3359));
    // 使えない番号と名前は、表を変えない
    for (const long id : {-1L, 0x1FFFL, 0x372BL, 0x7FFFL, 0xFFFFL}) assert(!Assignments::ValidId(id));
    assert(Assignments::ValidId(0x2000) && Assignments::ValidId(0x372A));
    for (const char *name : {"", ".bcres", "a.txt", "../a.bcres", "a\\b.bcres", "sd:a.bcres", "a\nb.bcres"}) assert(!Assignments::ValidFile(name) && !a.Set(0x3000, name));
    assert(!Assignments::ValidFile(std::string(Assignments::MaxName, 'a') + ".bcres"));
    assert(a.All().size() == 1);
    // フォルダは 1 つ下まで
    assert(a.Set(0x3359, "scoop/星 1.bcres") && Assignments::Parse(a.Text()).All() == a.All());
    for (const char *name : {"/a.bcres", "a/b/c.bcres", "./a.bcres", "scoop/", "scoop/.bcres", "scoop/a.txt", "..\\a.bcres"}) assert(!Assignments::ValidFile(name));
}
void TestChoices() {
    const auto c = Assignments::Choices("scoop", {"b.bcres", "a.bcres", "memo.txt"}, {"z.bcres", "c.BCRES", "x.png"}, 99);
    assert((c == std::vector<std::string>{"scoop/a.bcres", "scoop/b.bcres", "c.BCRES", "z.bcres"}));
    assert(Assignments::Shown(c[0]) == "a" && Assignments::Shown(c[3]) == "z");
    assert(Assignments::Choices("scoop", {"b.bcres"}, {"z.bcres"}, 1).size() == 1);
    assert((Assignments::Choices("", {}, {"z.bcres"}, 9) == std::vector<std::string>{"z.bcres"}));
}
void TestParse() {
    // 壊れた行は飛ばし、残りを読む。同じ番号は後の行。
    const auto a = Assignments::Parse("zzzz a.bcres\r\n3359 a.bcres\r\n33 b.bcres\n3359  \n\n28f6 c.bcres\n3359 d.bcres\nFFFF e.bcres\n28F6");
    assert(a.All().size() == 2 && *a.Find(0x3359) == "d.bcres" && *a.Find(0x28F6) == "c.bcres");
    assert(Assignments::Parse("").All().empty());
    Assignments full;
    for (unsigned i = 0; i < Assignments::Max; ++i) assert(full.Set(std::uint16_t(0x3000 + i), "a.bcres"));
    assert(!full.Set(0x3100, "a.bcres") && full.Set(0x3000, "b.bcres")); // 満杯でも、入れ替えはできる
}
using namespace game::model_preview;
using Point = std::array<float, 3>;
bool Near(const Point &a, const Point &b, float by = 1e-2f) { return std::fabs(a[0] - b[0]) < by && std::fabs(a[1] - b[1]) < by && std::fabs(a[2] - b[2]) < by; }
float Length(const Point &p) { return std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); }
// カタログのカメラで見た画素（上画面の中央が 0, 0。右と下が正）。
struct Seen { float x, y; };
Seen Look(const Point &p) {
    constexpr float Pitch = 4369 * Pi / 32768;
    const float c = std::cos(Pitch), s = std::sin(Pitch), depth = 200 - (p[1] * s + p[2] * c), zoom = 120 / std::tan(11 * Pi / 180);
    return {p[0] / depth * zoom, -(p[1] * c - p[2] * s) / depth * zoom};
}
void TestPlace() {
    const Bounds bounds{{3, -2, 5}, 10};
    for (unsigned angle = 0; angle < 65536; angle += 4096) { // 台に載せない物: 中心を原点に、大きさを揃える
        const auto m = Place(bounds, Stage::Plain, Upright(std::uint16_t(angle)));
        assert(Near(Apply(m, {3, -2, 5}), {0, 0, 0}));
        for (const Point &p : {Point{13, -2, 5}, Point{3, 8, 5}, Point{3, -2, -5}}) assert(std::fabs(Length(Apply(m, p)) - 30) < 1e-2f);
        assert(Apply(m, {3, 8, 5})[1] > 29); // 上は上のまま
    }
    // 1/4 回すと、+Z が +X へ来る（ゲームの Y 軸の回転と同じ向き）
    assert(Near(Apply(Place({{}, 30}, Stage::Plain, Upright(16384)), {0, 0, 30}), {30, 0, 0}));
    // 台: 等倍で、ゲームと同じ高さ。品は +X が上で、台と一緒に回る
    const Bounds hat{{16, 0, 0}, 20};
    for (const auto stage : {Stage::StandA, Stage::StandB, Stage::StandC}) {
        const float drop = stage == Stage::StandC ? 1 : 0;
        const auto m = Within(Place(hat, stage, {}), HeadBone(stage));
        assert(Near(Apply(m, {10, 0, 0}), {0, -8 - drop, 0}) && Near(Apply(m, {0, 0, 10}), {-5, -18 - drop, 8.660254f}));
        const auto turned = Within(Place(hat, stage, Upright(16384)), HeadBone(stage));
        assert(Near(Apply(turned, {0, 0, 10}), {8.660254f, -18 - drop, 5}));
    }
    assert(Near(Apply(Place({{0, 0, 15}, 46}, Stage::Umbrella, {}), {1, 2, 3}), {1, -16, 3})); // 傘も等倍
    // 元のモデルより大きい物だけ、入るまで縮める
    for (const float radius : {60.0f, 200.0f}) {
        const Bounds big{{radius, 0, 0}, radius};
        const auto m = Within(Place(big, Stage::StandB, {}), HeadBone(Stage::StandB));
        assert(Length(Apply(m, big.centre)) + radius * Scale(big, Stage::StandB) < HeadLimit + .1f && Scale({{}, radius}, Stage::Umbrella) * radius < UmbrellaLimit + .1f);
    }
}
void TestStage() {
    assert(StageOfKind(31, 0x29) == Stage::StandA && StageOfKind(31, 0x2B) == Stage::StandC && StageOfKind(32, 8) == Stage::Umbrella);
    for (const unsigned kind : {0x01u, 0x2Au, 0x2Cu, 0x30u}) assert(StageOfKind(31, kind) == Stage::StandB);
    assert(StageOfKind(1, 0x2A) == Stage::Plain && StageOfKind(0, 5) == Stage::Plain && StageOfKind(2, 0xE) == Stage::Plain); // 髪の花・道具・風船
    assert(StageOfLut("Lut_cap") == Stage::StandA && StageOfLut("Lut_acc") == Stage::StandB && StageOfLut("Lut_hlmt") == Stage::StandB && StageOfLut("Lut_umb") == Stage::Umbrella);
    assert(StageOfLut("Lut_tool") == Stage::Plain && StageOfLut("Lut_furniture") == Stage::Plain && StageOfLut("") == Stage::Plain && StageOfLut(nullptr) == Stage::Plain);
}
// 指を動かした向きに、手前の面が画面の上で動く。どんな向きになった後でも同じ。
void TestNudge() {
    constexpr float Pitch = 4369 * Pi / 32768;
    const Point front{0, 20 * std::sin(Pitch), 20 * std::cos(Pitch)};
    const auto moved = [&](const Spin &by, const Point &p) { return Look(Apply(Place({{}, 30}, Stage::Plain, by), p)); };
    assert(moved(Nudge(.1f, 0, 0), front).x > 5 && std::fabs(moved(Nudge(.1f, 0, 0), front).y) < .5f);
    assert(moved(Nudge(0, .1f, 0), front).y > 5 && std::fabs(moved(Nudge(0, .1f, 0), front).x) < .5f);
    const auto still = moved(Nudge(0, 0, .5f), front);
    assert(std::fabs(still.x) < 1e-2f && std::fabs(still.y) < 1e-2f); // 奥行きの軸の回りでは、真ん中は動かない
    assert(moved(Nudge(0, 0, .1f), {20, 0, 0}).y < -5); // 正 = 画面で左回り
}
ui::input::Snapshot Pad(std::uint16_t buttons, bool touching = false, int x = 0, int y = 0) {
    ui::input::Snapshot pad;
    pad.buttons = buttons; pad.touching = touching; pad.x = x; pad.y = y;
    return pad;
}
void TestTurner() {
    using features::item_model::Turner;
    using Event = Turner::Event;
    namespace button = ui::input::button;
    Turner t;
    t.Reset(0);
    const auto front = [&] { return Apply(Place({{}, 30}, Stage::Plain, t.Current()), {0, 0, 30}); };
    for (int i = 0; i < 64; ++i) assert(t.Step(Pad(0), true, true, false) == Event::None);
    assert(Near(front(), {30, 0, 0})); // 自動で 1/4 周
    assert(!t.Holds() && t.Step(Pad(0, true, 20, 10), true, true, true) == Event::None && t.Pressed() && t.Holds());
    assert(t.Step(Pad(0), true, true, false) == Event::Opened && t.On());
    const auto start = front();
    for (int i = 0; i < 30; ++i) t.Step(Pad(0), true, true, false);
    assert(Near(front(), start)); // 自動では回らない
    // 右へ引くと右へ、離しても少し滑って止まる
    for (int i = 0; i < 10; ++i) t.Step(Pad(0, true, 100 + 4 * i, 120), true, true, false);
    assert(!Near(front(), start, 1));
    for (int i = 0; i < 80; ++i) t.Step(Pad(0), true, true, false);
    const auto rest = front();
    t.Step(Pad(0), true, true, false);
    assert(Near(front(), rest, 1e-3f));
    // L と R は逆向き。同時なら動かない
    for (int i = 0; i < 9; ++i) t.Step(Pad(button::L), true, true, false);
    assert(!Near(front(), rest, 1));
    for (int i = 0; i < 9; ++i) t.Step(Pad(button::R), true, true, false);
    assert(Near(front(), rest));
    t.Step(Pad(button::L | button::R), true, true, false);
    assert(Near(front(), rest));
    // 引き始めがタブの外なら、タブの上で離しても閉じない
    t.Step(Pad(0, true, 100, 120), true, true, false);
    t.Step(Pad(0, true, 20, 10), true, true, true);
    assert(t.Step(Pad(0), true, true, false) == Event::None && t.On());
    // B で抜ける。離すまでは、カタログへ渡さない。向きは自動の回り方へ戻る
    assert(t.Step(Pad(button::B), true, true, false) == Event::Closed && !t.On() && t.Holds());
    assert(t.Step(Pad(button::B), true, true, false) == Event::None && t.Holds());
    for (int i = 0; i < 14; ++i) t.Step(Pad(0), true, true, false);
    assert(!t.Holds() && std::fabs(front()[1]) < 1e-2f);
    // 見本が無い時は開かない。タブの外で離したら何もしない
    t.Step(Pad(0, true, 20, 10), true, false, true);
    assert(t.Step(Pad(0), true, false, false) == Event::Refused && !t.On());
    t.Step(Pad(0, true, 20, 10), true, true, true);
    t.Step(Pad(0, true, 20, 90), true, true, false);
    assert(t.Step(Pad(0), true, true, false) == Event::None && !t.On());
    // カタログが閉じ始めたら、必ず抜ける
    t.Step(Pad(0, true, 20, 10), true, true, true);
    assert(t.Step(Pad(0), true, true, false) == Event::Opened && t.Step(Pad(0), false, true, false) == Event::Closed && !t.On());
}
void TestRows() {
    using game::turn_panel::Cells, game::turn_panel::RowCells, game::turn_panel::SplitRows;
    assert((SplitRows(u"骨がありません") == std::array<std::u16string_view, 2>{u"", u"骨がありません"}) && SplitRows(u"")[1].empty());
    assert(SplitRows(u"この道具に要る骨かアニメが無いので、使えません")[1] == u"使えません");
    for (const std::u16string_view text : {u"頂点の並びが半端です。「並びを自動で直す」をONにしてください", u"アニメの一覧が、モデルの中の材質・骨・メッシュと合いません", u"シェーダーは DefaultShader だけが使えます",
                                          u"読めないか、256KBより大きいファイルです", u"ああああああああああああああああああああああああああああああ"}) {
        const auto rows = SplitRows(text);
        assert(Cells(rows[0]) <= RowCells && Cells(rows[1]) <= RowCells && rows[0].size() + rows[1].size() == text.size());
    }
}
void TestMeasure() {
    const std::uint8_t nothing[64]{};
    const auto b = Measure(nothing, sizeof(nothing));
    assert(b.radius == 20 && b.centre[0] == 0); // 読めない物でも、割り算が壊れない
}
} // namespace
int main() {
    TestAssignments();
    TestChoices();
    TestParse();
    TestPlace();
    TestStage();
    TestNudge();
    TestTurner();
    TestRows();
    TestMeasure();
    std::puts("item_model_pick OK");
}
