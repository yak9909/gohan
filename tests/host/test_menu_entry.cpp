// 入力の枠（数値・選択・複数選択・ボタンの割り当て・実行の入力）を、試験用の spec で試験する。
// ボタンとタッチの両方で操作でき、結果がエンジンに返ることと、描画指示の中身を確かめる。
#include "menu/shell.hpp"
#include "menu_ids.hpp"
#include "menu_rig.hpp"
#include <cstdio>

using namespace menu_test;

namespace {
void Demand(const Rig &rig, bool wanted) {
    const auto claim = rig.shell.InputDemand();
    // 数字のキーボードが出ている間は、下のゲームの画面にも触らせない。
    namespace group = gohan::core::input_block::group;
    assert(claim.block == (!wanted ? 0 : rig.shell.BottomVisible(rig.now) ? group::Everything : group::Buttons));
    assert(claim.defer == 0);
}
u16 Idx(MenuId id) { return static_cast<u16>(id); }

struct Rec {
    s32 weather = 1;
    int weather_writes = 0;
    u32 pocket_input = 0;
    int pocket_runs = 0;
} g;

bool WeatherRead(s32 *value) {
    *value = g.weather;
    return true;
}
Result WeatherWrite(s32 value) {
    g.weather = value;
    ++g.weather_writes;
    return Result::Ok;
}
Result PocketRun(u32 input) {
    g.pocket_input = input;
    ++g.pocket_runs;
    return Result::Ok;
}
const Bound kBinds[] = {
    GOHAN_ITEM(MenuId::Weather, GameValue{.read = WeatherRead, .write = WeatherWrite}),
    GOHAN_ITEM(MenuId::Pocket, Trigger{.run_with = PocketRun}),
};

// 入力の枠の大きい数字（倍率 2）。行の値と区別する。
const Command *Large(const RecordingSurface &s, const std::string &text) {
    for (const Command &c : s.commands)
        if (c.kind == Command::Text && c.scale == 1 && c.numeric && c.bounds.x >= 236 && c.text == text) return &c;
    return nullptr;
}

// 下画面のキーを触って離す。
void Touch(Rig &rig, int row, int column) {
    const Rect r = NumberPad::KeyRect(row, column);
    rig.TapAt(r.x + r.w / 2, r.y + r.h / 2);
}
RecordingSurface Bottom(Rig &rig) {
    rig.Advance(300);
    RecordingSurface s(320, static_cast<int>(gohan::core::limits::RendererTexts), static_cast<int>(gohan::core::limits::RendererBottomRects));
    rig.shell.DrawBottom(s, rig.now);
    assert(s.dropped == 0);
    return s;
}

struct Fixture {
    Rig rig{kMenuItems, kMenuItemCount};
    Fixture() {
        g = Rec{};
        assert(rig.engine.BindAll(kBinds, sizeof(kBinds) / sizeof(kBinds[0])));
        rig.Open();
    }
    Engine &e() { return rig.engine; }
    // 現在のフォルダで目的の項目まで下へ進める（キー）。
    void Select(MenuId id) {
        int guard = 0;
        while (e().Selected() != Idx(id)) {
            rig.Tap(key::Down);
            assert(++guard < 40);
        }
    }
    void EnterFolder() {
        Select(MenuId::Folder);
        rig.Tap(key::A);
    }
    // 枠が出きる（160ms）まで進めて描く。
    RecordingSurface Draw() {
        rig.Advance(300);
        return rig.Draw();
    }
};

void NumberEntry() {
    Fixture f;
    f.EnterFolder();
    f.Select(MenuId::Num);
    f.rig.Tap(key::A);
    assert(f.e().Ui().kind == UiKind::Number && f.rig.shell.Modal());
    Demand(f.rig, true);
    RecordingSurface s = f.Draw();
    // 数字用の書体で大きく出し、ボタンの枠と決定・取消がある。説明や足は出さない。
    const Command *value = Large(s, "10");
    assert(value && value->numeric && value->scale == 1 && value->color == gohan::core::design::ca2::Color::Text);
    assert(s.HasText("打つ") && s.HasText("取消") && !s.HasText("±") && !s.HasText("HOTKEY"));
    assert(s.dropped == 0 && s.texts <= static_cast<int>(gohan::core::limits::RendererTexts) && s.rects <= static_cast<int>(gohan::core::limits::RendererRects));
    // 下画面に数字のキーボード。十字で選んで A で打つ。字は今の値の後ろに付き、決定で範囲（100 まで）に収まる。
    RecordingSurface pad = Bottom(f.rig);
    assert(pad.HasText("数値入力") && pad.HasText("MIN") && pad.HasText("決定") && pad.HasText("取消"));
    f.rig.Tap(key::Down);  // 7 → 4
    f.rig.Tap(key::Right); // 5
    f.rig.Tap(key::A);
    assert(Bottom(f.rig).HasText("105") && f.e().State(Idx(MenuId::Num)).value == 10);
    f.rig.Tap(key::Up);
    f.rig.Tap(key::Up); // 一番上から一番下（取消・決定）へ回る。右の列は決定
    f.rig.Tap(key::A);
    assert(f.e().Ui().kind == UiKind::None && !f.rig.shell.Modal());
    assert(f.e().State(Idx(MenuId::Num)).value == 100 && f.e().Applied(Idx(MenuId::Num)) == 10);
    assert(f.e().Dirty(Idx(MenuId::Num)));
    f.rig.Advance(300);
    assert(!f.rig.shell.BottomVisible(f.rig.now));
    // タッチ: 消す・打つ・決定。B は取り消し。
    f.rig.Tap(key::A);
    for (int i = 0; i < 4; ++i) Touch(f.rig, 4, 3);
    assert(Bottom(f.rig).HasText("0"));
    Touch(f.rig, 1, 2);
    Touch(f.rig, 1, 1);
    f.rig.Tap(key::B);
    assert(f.e().State(Idx(MenuId::Num)).value == 100 && !f.rig.shell.Modal());
    f.rig.Tap(key::A);
    for (int i = 0; i < 4; ++i) Touch(f.rig, 4, 3);
    Touch(f.rig, 1, 2);
    Touch(f.rig, 1, 1);
    // 決定に触れた指は、キーボードが閉じても、離すまでゲームに渡さない。
    const Rect ok = NumberPad::KeyRect(5, 1);
    f.rig.TouchAt(ok.x + 5, ok.y + 5);
    assert(!f.rig.shell.Modal() && f.e().State(Idx(MenuId::Num)).value == 65);
    assert(f.rig.shell.InputDemand().block & gohan::core::input_block::part::Touch);
    f.rig.Untouch();
    assert(!(f.rig.shell.InputDemand().block & gohan::core::input_block::part::Touch));
}

void PadKeys() {
    NumberPad pad;
    const auto touch = [&](int row, int column) {
        const Rect r = NumberPad::KeyRect(row, column);
        const auto answer = pad.Step(0, false, false, true, r.x, r.y);
        pad.Step(0, false, false, false, 0, 0);
        return answer;
    };
    const auto is = [&](const char *text) { return std::string(pad.Text()) == text; };
    pad.Open("数", 0, -50, 9999, Format::Decimal, 0);
    assert(touch(0, 0) == NumberPad::Answer::None && is("0")); // 開いた時に触れていた指は使わない
    touch(0, 0);
    touch(0, 3); // A は十進では打てない
    touch(4, 1); // 小数点も
    assert(is("7"));
    touch(4, 0);
    assert(is("-7") && pad.Value() == -7);
    touch(4, 0);
    touch(3, 0);
    touch(4, 2); // 70 → 16 進
    assert(pad.Hex() && is("46") && pad.Value() == 70);
    touch(0, 3);
    assert(is("46A") && pad.Value() == 0x46A);
    touch(4, 2);
    assert(!pad.Hex() && is("1130"));
    for (int i = 0; i < 30; ++i) touch(0, 2);
    assert(pad.Value() == 9999 && std::string(pad.Text()).size() == 20); // どれだけ打っても範囲に収まる
    touch(4, 3); // 満杯の時は符号も入らないので、1 字消す
    touch(4, 0);
    assert(pad.Value() == -50);
    assert(touch(5, 0) == NumberPad::Answer::Cancel && touch(5, 1) == NumberPad::Answer::Submit);
    pad.Close(0);
    pad.Open("量", 50, 1, 999, Format::Decimal1, 0);
    pad.Step(0, false, false, false, 0, 0);
    assert(is("5"));
    touch(4, 1);
    touch(4, 1);
    touch(1, 1);
    assert(is("5.5") && pad.Value() == 55);
    touch(4, 2); // 小数の値に 16 進は無い
    assert(!pad.Hex());
    for (int row = 0; row < NumberPad::Rows; ++row) { // キーは画面の中で、重ならない
        const Rect a = NumberPad::KeyRect(row, 0), b = NumberPad::KeyRect(row, 1);
        assert(a.x >= 0 && a.x + a.w < b.x && a.y + a.h <= 240 && b.x + b.w <= 320);
    }
}

void NumberIgnoresTouch() {
    Fixture f; f.EnterFolder(); f.Select(MenuId::Num); f.rig.Tap(key::A);
    f.rig.TapAt(280, 60); f.rig.TapAt(360, 30); // キーの無い所
    assert(f.e().Ui().kind == UiKind::Number);
    Touch(f.rig, 5, 1);
    assert(f.e().State(Idx(MenuId::Num)).value == 10);
}

void DecimalAndHex() {
    Fixture f;
    f.EnterFolder();
    f.Select(MenuId::Amount);
    f.rig.Tap(key::A);
    RecordingSurface s = f.Draw();
    assert(Large(s, "5"));
    Touch(f.rig, 4, 1);
    Touch(f.rig, 1, 1);
    s = f.Draw();
    assert(Large(s, "5.5"));
    f.rig.Tap(key::B);
    f.Select(MenuId::Hexv);
    f.rig.Tap(key::A);
    s = f.Draw();
    assert(Large(s, "0xFF"));
    f.rig.Tap(key::B);
}

void ListEntry() {
    Fixture f;
    f.EnterFolder();
    f.Select(MenuId::Weather);
    f.rig.Tap(key::A);
    assert(f.e().Ui().kind == UiKind::List);
    Demand(f.rig, true);
    RecordingSurface s = f.Draw();
    assert(s.HasText("晴れ") && s.HasText("雨") && s.HasText("雪") && !s.HasText("HOTKEY"));
    assert(s.dropped == 0 && s.texts <= static_cast<int>(gohan::core::limits::RendererTexts));
    f.rig.Tap(key::Down);
    f.rig.Tap(key::A); // 雪
    assert(f.e().State(Idx(MenuId::Weather)).value == 2 && f.e().Ui().kind == UiKind::None);
    f.rig.Tap(key::A);
    f.rig.TapAt(260, 30);
    assert(f.e().Ui().kind == UiKind::List);
    f.rig.Tap(key::Up); f.rig.Tap(key::Up); f.rig.Tap(key::A);
    assert(f.e().State(Idx(MenuId::Weather)).value == 0);
    assert(f.e().Commit(Idx(MenuId::Weather), f.rig.now) && g.weather == 0 && g.weather_writes == 1);
}

void CheckListEntry() {
    Fixture f;
    f.Select(MenuId::Multi);
    f.rig.Tap(key::A);
    assert(f.e().Ui().kind == UiKind::CheckList);
    Demand(f.rig, true);
    RecordingSurface s = f.Draw();
    // 選択中の空き（a）は白い輪、入っている b は ON の箱。字は箱の右に描く。
    assert(s.HasSprite("check.ring") && s.HasSprite("check.on") && s.HasText("b") && s.HasText("決定") && !s.HasText("取消"));
    assert(s.dropped == 0); // 箱と字を足しても、描画の予算では捨てない
    // apply の無い複数選択は、枠を開いたまま値を入れられない（要求も消えない）。
    assert(!f.e().EditUi(1) && f.e().Ui().kind == UiKind::CheckList);
    f.rig.Tap(key::A); // a を入れる
    s = f.Draw();
    assert(s.HasSprite("check.on.sel") && s.HasSprite("check.on"));
    f.rig.Tap(key::X);
    assert(f.e().State(Idx(MenuId::Multi)).value == 3 && f.e().Ui().kind == UiKind::None);
    // B も取消でなく決定。入れた値は適用待ちになる。
    f.rig.Tap(key::A);
    f.rig.Tap(key::Down); f.rig.Tap(key::Down);
    f.rig.Tap(key::A); // c を入れる
    f.rig.Tap(key::B);
    assert(f.e().State(Idx(MenuId::Multi)).value == 7 && f.e().Ui().kind == UiKind::None);
    assert(f.e().Dirty(Idx(MenuId::Multi)));
}

void KeyCapture() {
    Fixture f; f.EnterFolder(); f.Select(MenuId::Keyc); f.rig.Hold(key::A);
    assert(f.e().Ui().kind == UiKind::Key);
    Demand(f.rig, true);
    f.rig.Hold(key::A); f.rig.Release();
    assert(f.Draw().HasText("ボタンを押す"));
    f.rig.Hold(key::L); f.rig.Hold(key::L | key::R); f.rig.Release();
    assert(f.e().Ui().kind == UiKind::None && f.e().State(Idx(MenuId::Keyc)).value == (key::L | key::R));
    f.rig.Tap(key::A); f.rig.Release();
    f.rig.Hold(key::Select); f.rig.Advance(650); f.rig.Release();
    assert(f.e().Ui().kind == UiKind::None && f.e().State(Idx(MenuId::Keyc)).value == 0);
}

void HotkeyOfItem() {
    Fixture f;
    f.EnterFolder();
    f.Select(MenuId::How);
    f.rig.Tap(key::Y);
    assert(f.e().Ui().kind == UiKind::Key);
    f.rig.Release();
    f.rig.Hold(key::ZL | key::X);
    f.rig.Release();
    assert(f.e().State(Idx(MenuId::How)).hotkey == (key::ZL | key::X));
    f.rig.Tap(key::Y); f.rig.Tap(key::Select);
    assert(f.e().Ui().kind == UiKind::None && f.e().State(Idx(MenuId::How)).hotkey == (key::ZL | key::X));
}

void TriggerInputWhileClosed() {
    Fixture f;
    f.rig.Tap(key::Select);
    f.rig.Advance(400);
    assert(!f.e().Visible());
    Demand(f.rig, false);
    // 閉じたまま、ホットキー（R+X）で十六進の入力が下画面の中央に出る。
    f.rig.Hold(key::R | key::X);
    f.rig.Release();
    assert(f.e().Ui().kind == UiKind::TriggerInput && f.rig.shell.Modal());
    Demand(f.rig, true);
    RecordingSurface s = f.Draw();
    assert(Large(s, "0x0") && s.dropped == 0);
    bool centered = false;
    for (const Command &c : s.commands) centered = centered || (c.kind == Command::Slice && c.bounds.x == 236 && c.bounds.w == 160);
    assert(centered);
    Touch(f.rig, 2, 0);
    Touch(f.rig, 2, 0);
    Touch(f.rig, 5, 1);
    assert(g.pocket_runs == 1 && g.pocket_input == 0x11);
    assert(!f.rig.shell.Modal());
    Demand(f.rig, false);
}

// 公開操作の対象は一覧の選択と異なっていても、描画から結果送信まで保持する。
void EntryUsesRequestId() {
    Fixture f;
    const u16 selected = f.e().Selected(), folder = f.e().Folder();
    const auto num = Idx(MenuId::Num);
    f.e().Activate(num, f.rig.now);
    f.rig.Frame();
    assert(f.Draw().HasText("数"));
    Touch(f.rig, 4, 3);
    Touch(f.rig, 1, 1);
    Touch(f.rig, 5, 1);
    assert(f.e().State(num).value == 15 && f.e().State(selected).value == 0);
    assert(f.e().Selected() == selected && f.e().Folder() == folder);
    f.e().Activate(num, f.rig.now);
    f.rig.Frame();
    Touch(f.rig, 4, 3); f.rig.Tap(key::B);
    assert(f.e().State(num).value == 15);
    assert(f.e().OpenHotkey(num));
    f.rig.Frame(); f.rig.Release(); // 全ボタンを離してから収集する
    f.rig.Tap(key::ZR | key::Y);
    assert(f.e().State(num).hotkey == (key::ZR | key::Y));
    assert(f.e().Selected() == selected);
}
} // namespace

int main() {
    PadKeys();
    EntryUsesRequestId();
    NumberEntry();
    NumberIgnoresTouch();
    DecimalAndHex();
    ListEntry();
    CheckListEntry();
    KeyCapture();
    HotkeyOfItem();
    TriggerInputWhileClosed();
    std::puts("menu entry: ok");
    return 0;
}
