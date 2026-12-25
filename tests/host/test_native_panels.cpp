// Panel の排出順と、一覧・箱の公開 API を代役の描画先で検査する。
#include "ui/bottom_screen_panel.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/lists/catalog_list.hpp"
#include "ui/game_label.hpp"
#include "ui/cursor_repeat.hpp"
#include "game/panel_math.hpp"
#include "game/catalog_layout.hpp"
#include "game/catalog_content_selection.hpp"
#include "game/lyt/bclyt_edit.hpp"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cassert>
#include <cstdio>
using namespace gohan;
namespace {
unsigned held = 0, returned = 0;
bool Acquire(std::uint32_t n, bool) { held |= n; returned &= ~n; return true; }
bool Release(std::uint32_t n) { held &= ~n; return true; }
bool Returned(std::uint32_t n) { returned |= n; return true; }
ui::LeaseStatus Hidden() { ui::LeaseStatus s; s.stage = ui::LeaseStage::Hidden; s.hidden = true; return s; }
struct Content : game::PanelContent {
    int loading = 2, updates = 0, draws = 0, detached = 0, reset = 0;
    bool show = false, failed = false;
    game::PanelBuild Build() override {
        if (loading-- > 0) return game::PanelBuild::Pending;
        return failed ? game::PanelBuild::Failed : game::PanelBuild::Ready;
    }
    void Show(bool v) override { show = v; }
    void Update() override { ++updates; }
    bool Finished() const override { return updates >= 3; }
    void Draw() override { ++draws; }
    void Detach() override { ++detached; }
    void Reset() override { assert(!returned); ++reset; }
};
void Panel() {
    held = returned = 0;
    Content c; ui::BottomScreenPanel p(c, 1, false, {Acquire, Release, Returned});
    ui::LeaseStatus visible;
    p.Request(true); p.Step(visible);
    assert(held == 1 && c.loading == 2 && c.draws == 0); // 地図の退場待ちには確保しない
    p.Step(Hidden()); p.Request(false); p.Step(Hidden());
    assert(c.reset == 0 && held == 1); // Stop が組み立てを途中で壊さない
    p.Step(Hidden()); p.Step(Hidden()); p.Step(Hidden());
    assert(c.detached == 1 && c.reset == 0);
    const int draws = c.draws;
    p.Step(Hidden()); p.Step(Hidden()); assert(c.reset == 0 && c.draws == draws);
    p.Step(Hidden()); assert(c.reset == 1 && returned == 0);
    p.Step(Hidden()); assert(p.Drained() && returned == 1 && held == 0);
    p.Stop(); p.Request(true); p.Step(Hidden()); assert(p.Drained());
    held = returned = 0;
    Content f; f.loading = 0; f.failed = true;
    ui::BottomScreenPanel failed(f, 2, false, {Acquire, Release, Returned});
    failed.Request(true); failed.Step(Hidden());
    assert(f.detached == 1 && f.reset == 0);
    for (int i = 0; i < 4; ++i) failed.Step(Hidden());
    assert(failed.Drained() && f.reset == 1 && returned == 2);
    held = returned = 0;
    Content t; t.loading = 0;
    ui::BottomScreenPanel top(t, 4, true, {Acquire, Release, Returned});
    auto transition = visible; transition.stage = ui::LeaseStage::Restoring;
    top.Request(true); top.Step(transition); assert(t.loading == 0);
    top.Step(visible); assert(t.draws == 1); // 地図の取り直しと組み立てを重ねない
}
std::vector<game::CatalogRow> catalog_rows;
std::vector<game::LabelLine> label_lines;
int selected = 0, picked = -1, extra_calls = 0, label_draws = 0, label_sets = 0, label_retexts = 0;
bool catalog_shown = false, label_shown = false, locked = false;
int places = 0;
void Lists() {
    // 実際の選択判定を使い、ゲームの選択更新・音だけを代役にする。
    int current = 0, selections = 0, sounds = 0;
    auto move = [&](int count, int requested) {
        game::SelectCatalogRow(count, current, requested, [&](int next, int before) {
            assert(before == current); current = next; ++selections;
        }, [&] { assert(selections == sounds + 1); ++sounds; });
        assert(selections == sounds);
    };
    move(40, 0); move(40, -1); assert(sounds == 0);
    move(40, 1); assert(current == 1 && sounds == 1);
    move(40, 1); assert(sounds == 1); // 同じ行・反復待ち
    move(40, 7); assert(current == 7 && sounds == 2); // ページ移動も1回
    move(40, 100); assert(current == 39 && sounds == 3);
    move(40, 40); move(40, 100); assert(sounds == 3); // 下端
    move(40, -6); assert(current == 0 && sounds == 4);
    move(40, -1); move(1, 1); move(1, -1); move(0, 1); assert(sounds == 4);
    held = returned = 0;
    ui::lists::CatalogList list;
    std::vector<ui::lists::Row> rows;
    for (unsigned i = 0; i < 40; ++i) rows.push_back({"name", i + 1, "prefix", "extra"});
    assert(list.Show(std::move(rows), "message", true));
    list.Step(Hidden(), 0, 0, false, 0, 0, false);
    assert(catalog_rows.size() == 40 && catalog_rows[3].message == 4 &&
           catalog_rows[3].prefix == "prefix" && catalog_rows[3].extra == "extra");
    list.Step(Hidden(), ui::lists::DpadRepeat::Right, 100, false, 0, 0, false);
    assert(selected == 6);
    list.Step(Hidden(), ui::lists::DpadRepeat::Right, 499, false, 0, 0, false); assert(selected == 6);
    list.Step(Hidden(), ui::lists::DpadRepeat::Right, 500, false, 0, 0, false); assert(selected == 12);
    list.Step(Hidden(), 0, 501, false, 0, 0, true); assert(list.TakeDecision() == 12);
    list.Step(Hidden(), 0, 502, false, 0, 0, true); assert(list.TakeDecision() == -1);
    picked = 35; list.Step(Hidden(), 0, 503, false, 0, 0, false); assert(list.TakeDecision() == 35);
    // 出したまま行の追加テキストだけを替える。選択も一覧の番号も変わらず、組み直しても残る。
    {
        const auto number = list.Generation();
        list.SetExtra(3, "400%"); list.SetExtra(40, "x"); list.SetExtra(-1, "x");
        assert(catalog_rows[3].extra == "400%" && catalog_rows[4].extra == "extra" && selected == 12 && list.Generation() == number);
    }
    // メニュー中は方向・A・タッチの決定を処理しない。
    picked = 8;
    list.Step(Hidden(), ui::lists::DpadRepeat::Right, 504, true, 20, 30, true, false);
    assert(selected == 12 && list.TakeDecision() == -1);
    list.Step(Hidden(), 0, 505, false, 0, 0, false);
    assert(list.TakeDecision() == -1);
    // ゲームが地図を自動復帰させても、再入場には同じ行の一括データを再設定する。
    for (unsigned i = 0; i < 8; ++i) list.Step({}, 0, 510 + i, false, 0, 0, false);
    for (unsigned i = 0; i < 3; ++i) list.Step(Hidden(), 0, 520 + i, false, 0, 0, false);
    assert(catalog_rows.size() == 40 && catalog_rows[3].message == 4);
    assert(selected == 12); // 選んでいた行に戻す
    assert(catalog_rows[3].extra == "400%");
    list.Close();
    list.Step(Hidden(), 0, 599, false, 0, 0, true);
    assert(list.TakeDecision() == -1); // 閉じる途中のAを決定として出さない
    for (unsigned i = 0; i < 10; ++i) list.Step(Hidden(), 0, 600 + i, false, 0, 0, false);
    assert(list.Drained());
    assert(list.Show({{"new", 0, "", ""}}));
    for (unsigned i = 0; i < 3; ++i) list.Step(Hidden(), 0, 700 + i, false, 0, 0, false);
    assert(catalog_rows.size() == 1 && catalog_rows[0].text == "new");
    assert(selected == 0); // 新しい一覧は先頭から
    // 開閉・差し替えを各段で繰り返しても、最後に指定した一覧へ収束する。
    for (unsigned i = 0; i < 12; ++i) {
        list.Close();
        list.Step(Hidden(), 0, 710 + i * 2, false, 0, 0, false);
        assert(list.Show({{"last", 0, "", ""}}));
        list.Step(Hidden(), 0, 711 + i * 2, false, 0, 0, false);
    }
    for (unsigned i = 0; i < 20; ++i) list.Step(Hidden(), 0, 750 + i, false, 0, 0, false);
    assert(!list.Drained() && catalog_shown && catalog_rows.size() == 1 && catalog_rows[0].text == "last");
    list.Close();
    for (unsigned i = 0; i < 20; ++i) list.Step(Hidden(), 0, 770 + i, false, 0, 0, false);
    assert(list.Drained());
    list.Stop();
    for (unsigned i = 0; i < 10; ++i) list.Step(Hidden(), 0, 800 + i, false, 0, 0, false);
    assert(list.Drained() && !list.Show({{"after stop", 0, "", ""}}));
}
void Preview() {
    // A で決めない一覧: 十字で動いたら決定も出す。外から合わせた時は決定にしない。
    held = returned = 0;
    ui::lists::CatalogList list;
    std::vector<ui::lists::Row> rows(20, {"x", 0, "", ""});
    list.Select(9); // 前の一覧へ合わせ損ねた物は持ち越さない
    assert(list.Show(rows, {}, false, false));
    list.Step(Hidden(), 0, 0, false, 0, 0, false);
    list.Step(Hidden(), 0, 1, false, 0, 0, false);
    assert(selected == 0 && list.TakeDecision() == -1);
    list.Select(5);
    list.Step(Hidden(), 0, 2, false, 0, 0, false);
    assert(selected == 5 && list.TakeDecision() == -1);
    list.Step(Hidden(), ui::lists::DpadRepeat::Down, 3, false, 0, 0, false);
    assert(selected == 6 && list.TakeDecision() == 6);
    list.Step(Hidden(), 0, 4, false, 0, 0, true);
    assert(list.TakeDecision() == -1);
    // 出入りの間に押した分は捨てるが、押し続けの時間は数える（終わった瞬間には動かない）。
    locked = true;
    list.Step(Hidden(), ui::lists::DpadRepeat::Down, 10, false, 0, 0, false);
    locked = false;
    list.Step(Hidden(), ui::lists::DpadRepeat::Down, 30, false, 0, 0, false);
    assert(selected == 6 && list.TakeDecision() == -1);
    list.Step(Hidden(), ui::lists::DpadRepeat::Down, 410, false, 0, 0, false);
    assert(selected == 7 && list.TakeDecision() == 7);
    // 触れて決まった直後に十字で動いたら、動いた先が勝つ。外から合わせたら、決まった行は捨てる。
    list.Step(Hidden(), 0, 411, false, 0, 0, false);
    picked = 7;
    list.Step(Hidden(), ui::lists::DpadRepeat::Down, 412, false, 0, 0, false);
    assert(selected == 8 && list.TakeDecision() == 8);
    picked = 8; list.Select(3);
    list.Step(Hidden(), 0, 413, false, 0, 0, false);
    assert(selected == 3 && list.TakeDecision() == -1);
    // 差し替えると番号が変わる。
    const auto generation = list.Generation();
    assert(list.Show(rows, {}, false, false) && list.Generation() != generation);
    for (unsigned i = 0; i < 9; ++i) list.Step(Hidden(), 0, 414, false, 0, 0, false);
    // 端では動かないので決定も出さない。
    list.Select(19); list.Step(Hidden(), 0, 420, false, 0, 0, false);
    list.Step(Hidden(), ui::lists::DpadRepeat::Down, 421, false, 0, 0, false);
    assert(selected == 19 && list.TakeDecision() == -1);
    list.Stop();
    for (unsigned i = 0; i < 10; ++i) list.Step(Hidden(), 0, 500 + i, false, 0, 0, false);
}
bool chat_open = true;
int confirms = 0;
bool front = false;
void OverChat() {
    // チャットの上の一覧: 前に描き、A は行の決定を通し、チャットが消えたら退場を待たずに片付ける。
    held = returned = 0; chat_open = true; confirms = 0; front = false;
    ui::lists::CatalogList list;
    ui::LeaseStatus shown;
    assert(list.Show({{"a", 0, "", ""}, {"b", 0, "", ""}}, {}, false, true, true));
    for (unsigned i = 0; i < 3; ++i) list.Step(shown, 0, 900 + i, false, 0, 0, false);
    assert(catalog_shown && (held & 1));
    selected = 1;
    list.Step(shown, 0, 910, false, 0, 0, true);
    assert(confirms == 1 && front && list.TakeDecision() == 1);
    list.Step(shown, 0, 911, false, 0, 0, true); assert(confirms == 1); // 押したままは 1 回
    chat_open = false;
    list.Step(shown, 0, 920, false, 0, 0, false);
    assert(catalog_shown); // 退場のアニメ（Show(false)）を通さない
    for (unsigned i = 0; i < 5; ++i) list.Step(shown, 0, 921 + i, false, 0, 0, false);
    assert(list.Drained() && !(held & 1));
    catalog_shown = false; chat_open = true;
}
void Layout() {
    std::vector<std::uint8_t> raw(20, 0);
    std::memcpy(raw.data(), "CLYT", 4); raw[4] = 0xFF; raw[5] = 0xFE; raw[6] = 20;
    auto put = [&](unsigned pos, unsigned value) { std::memcpy(raw.data() + pos, &value, 4); };
    for (unsigned i = 0; i < 9; ++i) {
        const unsigned pos = raw.size(); raw.resize(pos + 116, 0);
        std::memcpy(raw.data() + pos, i ? "txt1" : "pan1", 4); put(pos + 4, 116);
        char name[16]; if (!i) std::strcpy(name, "N_frame_00");
        else std::snprintf(name, sizeof(name), "T_itm_%02u", i - 1);
        std::memcpy(raw.data() + pos + 12, name, std::strlen(name));
        const float x = 10, w = 100, font = 20;
        std::memcpy(raw.data() + pos + 36, &x, 4);
        std::memcpy(raw.data() + pos + 68, &w, 4);
        std::memcpy(raw.data() + pos + 100, &font, 4); std::memcpy(raw.data() + pos + 104, &font, 4);
        raw[pos + 85] = 0x5A; // 配置の隣の欄を編集で壊さない
    }
    put(12, raw.size()); put(16, 9);
    const auto result = game::MakeCatalogExtraLayout(raw.data(), raw.size());
    game::lyt::BclytEdit edited; assert(edited.Load(result.data(), result.size()) && edited.SectionCount() == 17);
    float rect[4], font;
    assert(edited.GetRect(edited.FindByName("N_frame_00"), rect) && rect[0] == -3 && rect[2] == 126);
    assert(edited.GetRect(edited.FindByName("T_id_07"), rect) && rect[0] == -47 && rect[2] == 47);
    assert(edited.GetFloat(edited.FindByName("T_id_03"), 92, font) && std::abs(font - 13) < 0.001);
    assert(edited.GetFloat(edited.FindByName("T_itm_03"), 92, font) && font == 20);
    unsigned duplicates = 0;
    for (unsigned pos = 20; pos < result.size();) {
        unsigned bytes; std::memcpy(&bytes, result.data() + pos + 4, 4);
        if (!std::memcmp(result.data() + pos + 12, "T_id_", 5)) {
            assert(result[pos + 84] == 4 && result[pos + 85] == 0x5A); ++duplicates;
        }
        pos += bytes;
    }
    assert(duplicates == 8);
    auto bad = raw; bad[0] = 0; assert(game::MakeCatalogExtraLayout(bad.data(), bad.size()).empty());
    // 8行揃っていなければ、半端な追加テキストを出さない。
    bad = raw; bad[20 + 8 * 116 + 12] = 'X';
    assert(game::MakeCatalogExtraLayout(bad.data(), bad.size()).empty());
}
void Labels() {
    held = returned = 0;
    ui::GameLabel labels;
    assert(labels.Declare(0, {{"first", 0}, {"second", 1}}));
    assert(labels.Declare(1, {{"another owner", 0}}));
    labels.Step({});
    assert(label_lines.size() == 3 && label_lines[1].row == 1 && label_lines[2].text == "another owner");
    for (int i = 0; i < 10; ++i) labels.Step({});
    // 出ている間に同じ中身を宣言しても組み直さない。文字と赤だけ変われば、出したまま書き換える。
    const int sets = label_sets;
    assert(labels.Declare(1, {{"another owner", 0}}));
    for (int i = 0; i < 10; ++i) labels.Step({});
    assert(label_sets == sets && label_retexts == 0);
    assert(labels.Declare(1, {{"changed", 0, true}}));
    for (int i = 0; i < 10; ++i) labels.Step({});
    assert(label_sets == sets && label_retexts == 1 && label_lines[2].text == "changed" && label_lines[2].alert);
    // 片付けで引っ込んだ後は、宣言が同じままでも出し直す。
    labels.Cleanup();
    for (int i = 0; i < 60; ++i) labels.Step({});
    assert(label_sets == sets + 1 && label_shown && label_lines.size() == 3);
    assert(!labels.Declare(8, {{"bad owner", 0}}));
    assert(!labels.Declare(2, std::vector<ui::LabelLine>(6)));
    assert(labels.Declare(0, {}));
    for (int i = 0; i < 10; ++i) labels.Step({});
    assert(label_lines.size() == 1 && label_lines[0].text == "changed");
    labels.Stop(); for (int i = 0; i < 10; ++i) labels.Step({});
    assert(labels.Drained() && !labels.Declare(0, {{"stopped", 0}}));
}
}
namespace gohan::ui::bottom_screen_lease {
bool Acquire(std::uint32_t n, bool chat) { return ::Acquire(n, chat); }
bool Release(std::uint32_t n) { return ::Release(n); }
bool ResourcesReturned(std::uint32_t n) { return ::Returned(n); }
}
namespace gohan::game::chat {
bool Open() { return chat_open; }
}
namespace gohan::game {
bool CatalogContent::Set(std::vector<CatalogRow> r, std::string, bool e) { catalog_rows = std::move(r); extra_calls += e; return true; }
void CatalogContent::SetExtra(int n, const std::string &t) { catalog_rows[unsigned(n)].extra = t; }
PanelBuild CatalogContent::Build() { return PanelBuild::Ready; }
void CatalogContent::Show(bool b) { catalog_shown = b; }
void CatalogContent::Update() {}
bool CatalogContent::Finished() const { return !catalog_shown; }
void CatalogContent::Draw() {}
void CatalogContent::Detach() {}
void CatalogContent::Reset() { catalog_rows.clear(); }
void CatalogContent::Select(int n) { selected = std::clamp(n, 0, int(catalog_rows.size()) - 1); }
void CatalogContent::Place(int n) { selected = n; ++places; }
int CatalogContent::Selected() const { return selected; }
int CatalogContent::VisibleRows() const { return 6; }
int CatalogContent::TakeDecision() { const int n = picked; picked = -1; return n; }
bool CatalogContent::InputLocked() const { return locked; }
int CatalogContent::Confirm() { ++confirms; front = front_; return selected; }
bool LabelContent::Set(std::vector<LabelLine> lines, Placement) { label_lines = std::move(lines); ++label_sets; return true; }
bool LabelContent::Retext(const std::vector<LabelLine> &lines) {
    if (lines.size() != label_lines.size()) return false;
    for (unsigned i = 0; i < lines.size(); ++i) if (lines[i].row != label_lines[i].row) return false;
    label_lines = lines; ++label_retexts; return true;
}
PanelBuild LabelContent::Build() { return PanelBuild::Ready; }
void LabelContent::Show(bool b) { label_shown = b; }
void LabelContent::Update() {}
bool LabelContent::Finished() const { return !label_shown; }
void LabelContent::Draw() { ++label_draws; }
void LabelContent::Detach() {}
void LabelContent::Reset() { label_lines.clear(); }
}
int main() {
    // メニューの間は一覧へ渡さず、閉じた後も各ボタン・タッチを離すまで使わない。
    ui::native_panels::InputGate gate;
    ui::input::Snapshot pad{ui::input::button::A | ui::input::button::Down, true, 20, 30};
    gate.Block(true);
    assert(gate.Filter(pad).buttons == 0 && !gate.Filter(pad).touching);
    gate.Block(false);
    assert(gate.Filter(pad).buttons == 0 && !gate.Filter(pad).touching);
    pad.buttons = ui::input::button::Down;
    assert(gate.Filter(pad).buttons == 0);
    pad.buttons |= ui::input::button::A;
    assert(gate.Filter(pad).buttons == ui::input::button::A);
    pad = {};
    gate.Filter(pad);
    pad = {ui::input::button::Down, true, 20, 30};
    assert(gate.Filter(pad).buttons == ui::input::button::Down && gate.Filter(pad).touching);
    assert(gate.Filter(pad, true).buttons == 0);
    assert(!gate.Filter(pad).touching);

    Panel(); Lists(); Preview(); OverChat(); Labels(); Layout();
    int owned, foreign;
    assert(game::OwnedDrag(&owned, &owned, 1, 0, 2));
    assert(!game::OwnedDrag(&foreign, &owned, 1, 0, 2));
    assert(!game::OwnedDrag(&owned, &owned, 0, 0, 2));
    assert(!game::OwnedDrag(&owned, &owned, 1, 1, 2));
    assert(!game::OwnedDrag(&owned, &owned, 1, 0, 3));
    assert(!game::OwnedDrag(nullptr, nullptr, 1, 0, 2));
    assert(game::HalfDrag(-15, 25) == 5 && game::HalfDrag(10, 4) == 7);
    assert(game::LabelWidth(10) == 98.0f * 1.3f && game::LabelWidth(200) == 260);
    assert(game::LabelNext(-192, 100) > -192);
    // 箱の文字幅の見積もり: 半角 9・全角 15。
    assert(game::LabelTextWidth(u"ab設置", 4) == 9 * 2 + 15 * 2);
    {   // 押し続け: 押した瞬間に 1 回、12 ティック後から 4 ティックごと。連続中に足した向きは待たない。
        ui::CursorRepeat r;
        unsigned fired[40]{};
        for (unsigned t = 0; t < 40; ++t) fired[t] = r.Step(ui::CursorRepeat::Up);
        assert(fired[0] == ui::CursorRepeat::Up && fired[1] == 0 && fired[11] == 0);
        assert(fired[15] == ui::CursorRepeat::Up && fired[19] == ui::CursorRepeat::Up && fired[16] == 0);
        assert(r.Step(ui::CursorRepeat::Up | ui::CursorRepeat::Right) & ui::CursorRepeat::Right);
        r.Reset(); r.Step(0);
        assert(r.Step(ui::CursorRepeat::Left) == ui::CursorRepeat::Left && r.Step(ui::CursorRepeat::Left) == 0);
    }
    std::puts("test_native_panels: OK");
}
