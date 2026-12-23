// 漢字変換の進行（features/kanji/ime）。入力欄・エンジン・入力・表示は代役。
#include "features/kanji/ime.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "game/chat.hpp"
#include "game/chat_edit.hpp"
#include "game/kanji_service.hpp"
#include "menu/notice.hpp"
#include "ui/candidate_bar.hpp"
#include "ui/native_panel_input.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

using namespace gohan;
using State = game::chat::Conversion::State;
using Start = game::chat::Conversion::Start;
namespace button = ui::input::button;

namespace {
ui::input::Snapshot device;
std::uint32_t now = 1000, key = 0;
bool chat_open = false, paused = false, waiting = true, fits = true, engine_fails = false;
// 入力欄
bool enabled = false, applied = false, reverted = false;
bool (*keys)() = nullptr;
game::chat::edit::Request request{};
State state = State::Idle;
std::u16string field;
int enters = 0;
bool selected = false;
game::chat::edit::Request last_edit{};
bool consumed = false;
// エンジン
bool busy = false, done = false, resident = false, work_converts = false;
auto engine_failure = game::kanji::Failure::Allocate;
int requests = 0, releases = 0, notices = 0;
auto output = std::make_unique<game::kanji::Output>();
// 表示
bool shown = false;
ui::candidate_bar::View view;

void Finish() { if (busy) { busy = false; done = true; } }
// ゲームの 1 フレーム: キーボードの入力待ち → 毎フレームの処理。
void Frame() {
    using game::chat::edit::Request;
    now += 16;
    consumed = false;
    if (chat_open && waiting && !paused && enabled) {
        if (request == Request::Begin) state = key ? State::Reading : State::Idle;
        if (request == Request::Apply && state != State::Idle) { state = State::Chosen; applied = fits; }
        if (request == Request::Enter) { ++enters; state = State::Idle; applied = false; key = 0; }
        if (request >= Request::SelectAll) last_edit = request;
        request = Request::None;
        consumed = keys && keys();
    }
    features::kanji::ime::Seen(true, button::B);
    core::frame::Global().Dispatch();
}
core::input_block::Mask Blocked() {
    core::input_block::Effective effective;
    std::uint32_t generation = 0;
    core::input_block::Global().Read(effective, generation);
    static core::input_block::Mask last = 0;
    if (generation) last = effective.block;
    return last & ~core::input_block::part::Select;
}
void Open(std::uint32_t reading) {
    device = {}; paused = false; fits = true; applied = false; state = State::Idle;
    ui::native_panels::PanelInput().Block(false);
    chat_open = false; key = 0;
    Frame(); Finish(); Frame();
    chat_open = true; enters = 0;
    Frame(); Finish(); Frame(); // 用意
    key = reading;
    for (int i = 0; i < 4; ++i) Frame();
    assert(busy && shown && view.busy);
}
void Candidates(std::uint32_t reading) {
    Open(reading);
    Finish(); Frame();
    assert(!view.busy && view.cells.size() == 2);
}
void Press(std::uint16_t buttons) { device.buttons = buttons; Frame(); }
void Tap(int x) { device.touching = true; device.x = x; device.y = 58; Frame(); Frame(); device = {}; Frame(); Frame(); Frame(); }
} // namespace

namespace gohan::ui::input {
Snapshot Read() { return device; }
std::uint32_t NowMs() { return now; }
} // namespace gohan::ui::input
namespace gohan::menu { bool PostText(const char *, const char *, bool) { ++notices; return true; } }
namespace gohan::game::chat {
bool Open() { return chat_open; }
namespace edit {
void Enable(bool on, bool (*k)()) { enabled = on; keys = k; if (!on) Cancel(); }
void Compose(bool) {}
bool Ready() { return true; }
bool Paused() { return paused; }
bool Pending() { return request != Request::None; }
bool Post(Request r) { if (Pending()) return false; request = r; return true; }
bool PostApply(std::span<const char16_t> text) {
    if (!Post(Request::Apply)) return false;
    field.assign(text.begin(), text.end());
    return true;
}
void Cancel() { request = Request::None; state = State::Idle; applied = false; }
std::uint32_t TargetKey() { return key; }
State Current() { return state; }
bool Applied() { return applied; }
Start BeginResult() { return state == State::Idle ? Start::NoTarget : Start::Ok; }
std::span<const char16_t> Reading() { return std::u16string_view(u"かんじ"); }
bool TakeReverted() { return std::exchange(reverted, false); }
int Shift() { return 0; }
bool PanelExtended() { return true; }
bool AllSelected() { return selected; }
bool KeyPictures() { return true; }
} // namespace edit
} // namespace gohan::game::chat
namespace gohan::game::kanji {
bool Preload() { if (resident) return false; busy = true; work_converts = false; return true; }
bool Request(std::span<const char16_t>) { if (busy) return false; ++requests; busy = work_converts = true; return true; }
bool Poll(Report &report) {
    if (!done) return false;
    done = false;
    resident = !engine_fails;
    report = {};
    if (engine_fails) report.failure = engine_failure;
    else report.converted = work_converts;
    return true;
}
bool Busy() { return busy || done; }
bool Resident() { return resident; }
const Output *Candidates() { return output.get(); }
bool Release() { if (busy) return false; done = resident = false; ++releases; return true; }
} // namespace gohan::game::kanji
namespace gohan::ui::candidate_bar {
void Show(const View &v) { view = v; shown = true; }
void Hide() { shown = false; }
float TextWidth(std::u16string_view text) { return 16.0f * float(text.size()); }
bool Drawable(std::u16string_view text) { return text.find(u'〓') == text.npos; }
} // namespace gohan::ui::candidate_bar

int main() {
    const std::u16string_view words[] = {u"漢字", u"〓", u"感じ"};
    output->count = 3;
    for (int i = 0; i < 3; ++i) {
        std::copy(words[i].begin(), words[i].end(), output->text[i]);
        output->lengths[i] = std::uint16_t(words[i].size());
    }
    assert(features::kanji::ime::Wire());
    Frame(); Frame();

    // 描けない候補を除いて出す。候補の間だけ十字キーを止める。選ぶと入る。
    Candidates(1);
    assert(Blocked() == core::input_block::group::DPad);
    Press(button::Right); Press(0); Frame();
    assert(field == u"漢字" && state == State::Chosen && enters == 0);
    Press(button::Right); Press(0); Frame();
    assert(field == u"感じ");
    // 候補が出る前・メニューの間から押している向きは、離すまで効かない。
    Open(2);
    field.clear();
    Press(button::Right); Finish();
    for (int i = 0; i < 30; ++i) Frame();
    assert(view.cells.size() == 2 && field.empty());
    ui::native_panels::PanelInput().Block(true);
    Press(0); Press(button::Left);
    ui::native_panels::PanelInput().Block(false);
    for (int i = 0; i < 30; ++i) Frame();
    assert(field.empty());
    Press(0); Press(button::Left); Frame();
    assert(field == u"感じ");
    // 両方を押して、後から押した方だけを離しても、残った方は動かず、送りも続かない。
    Candidates(20);
    field.clear();
    Press(button::Right); Press(0); Frame(); // 1 番目
    assert(field == u"漢字");
    Press(button::Left); Frame();
    assert(field == u"感じ");
    Press(button::Left | button::Right); Frame();
    assert(field == u"漢字");
    field.clear();
    Press(button::Left);
    for (int i = 0; i < 30; ++i) Frame();
    assert(field.empty());
    // 右を押したまま左を足すと、左へ 1 回。
    Press(0); Press(button::Right); Frame();
    assert(field == u"感じ");
    Press(button::Left | button::Right); Frame();
    assert(field == u"漢字");
    // 同時に押したら右。
    Press(0); field.clear();
    Press(button::Left | button::Right); Frame();
    assert(field == u"感じ");
    // メニューの間に離して押し直した向きは、閉じた後の押し直し 1 回目から効く。
    Press(0); field.clear();
    Press(button::Left); Frame();
    assert(field == u"漢字");
    ui::native_panels::PanelInput().Block(true);
    Press(button::Left); Press(0);
    ui::native_panels::PanelInput().Block(false);
    Frame(); field.clear();
    Press(button::Left); Frame();
    assert(field == u"感じ");
    Press(0);
    // コマンドがキーボードを止めても、候補と入れた物は残る。
    const int before = requests;
    paused = true;
    Press(0);
    assert(!shown && Blocked() == 0);
    for (int i = 0; i < 100; ++i) Frame();
    paused = false;
    Frame();
    assert(shown && view.cells.size() == 2 && state == State::Chosen && requests == before);
    // 止まっている間に押したホットキーは、離して押し直すまで効かない。
    paused = true; Press(button::B); paused = false;
    Frame(); Frame();
    assert(enters == 0 && !consumed);
    Press(0); Press(button::B);
    assert(consumed); // 同じフレームから取消へ渡さない
    Frame();
    assert(enters == 1 && consumed);
    Frame(); assert(enters == 1);
    Press(0); assert(!consumed);
    // タッチ 1 回で入れて確定。
    Candidates(3);
    field.clear();
    Tap(20); assert(field == u"漢字" && enters == 1);
    // 自前のキー。候補が無くても効き、押している間はタッチを渡さない。
    using game::chat::edit::Request;
    const auto touch = [](int x, int y) { device.touching = true; device.x = static_cast<decltype(device.x)>(x); device.y = static_cast<decltype(device.y)>(y); Frame(); };
    touch(290, 55);
    assert(view.pressed == ui::candidate_bar::Key::SelectAll && (Blocked() & core::input_block::part::Touch));
    device = {}; Frame(); Frame();
    assert(last_edit == Request::SelectAll && !(Blocked() & core::input_block::part::Touch));
    selected = true;
    touch(290, 55); device = {}; Frame(); Frame();
    assert(last_edit == Request::Deselect && view.all_selected);
    selected = false;
    touch(285, 10); Frame();
    assert(last_edit == Request::Left);
    device = {}; Frame();
    // メニューを開いている間に押したままの指は効かない。
    last_edit = Request::None;
    ui::native_panels::PanelInput().Block(true);
    touch(305, 10); Frame();
    ui::native_panels::PanelInput().Block(false);
    for (int i = 0; i < 30; ++i) Frame();
    assert(last_edit == Request::None);
    device = {}; Frame();
    // 入り切らない候補は確定しない。
    Candidates(4);
    fits = false;
    Tap(20);
    assert(enters == 0 && view.cells.size() == 2);
    // 候補の表示中に閉じても、遮断が残らない。領域を返す。
    const int released = releases;
    chat_open = false; Frame();
    assert(!shown && Blocked() == 0 && releases == released + 1);
    // 後退で読みへ戻したら、同じ読みを取り直す。
    Candidates(5);
    const int count = requests;
    state = State::Idle; reverted = true;
    for (int i = 0; i < 4; ++i) Frame();
    assert(requests == count + 1);
    Finish(); Frame();
    // 入力待ちにならず受け取られない依頼は 1 秒で諦める。
    waiting = false; state = State::Idle; key = 6; Frame(); Frame();
    assert(view.busy);
    for (int i = 0; i < 70; ++i) Frame();
    assert(!view.busy);
    waiting = true;
    // メモリの不足: 先の用意の失敗は知らせない。変換で足りなければ 1 回だけ知らせ、次の読みで取り直す。
    chat_open = false; Frame();
    engine_fails = true; chat_open = true; key = 0;
    Frame(); Finish(); Frame(); Frame();
    assert(notices == 0);
    key = 7;
    for (int i = 0; i < 10; ++i) { Frame(); Finish(); }
    assert(notices == 1 && !view.busy);
    key = 8;
    for (int i = 0; i < 10; ++i) { Frame(); Finish(); }
    assert(notices == 1 && !view.busy);
    engine_fails = false; key = 9;
    for (int i = 0; i < 10; ++i) { Frame(); Finish(); }
    assert(notices == 1 && view.cells.size() == 2);
    // ほかの失敗は、開き直すまで試さない。
    chat_open = false; Frame();
    engine_fails = true; engine_failure = game::kanji::Failure::Dictionary; chat_open = true; key = 10;
    Frame(); Finish(); Frame();
    const int tried = requests;
    for (int i = 0; i < 10; ++i) { key = 11 + std::uint32_t(i); Frame(); Finish(); }
    assert(notices == 2 && requests == tried && !view.busy);
    features::kanji::ime::Shutdown();
    std::puts("kanji ime: OK");
}
