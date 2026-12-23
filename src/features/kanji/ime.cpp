#include "features/kanji/ime.hpp"
#include "core/format.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "features/kanji/bar.hpp"
#include "features/kanji/keys.hpp"
#include "game/chat.hpp"
#include "game/chat_edit.hpp"
#include "game/kanji_service.hpp"
#include "menu/notice.hpp"
#include "ui/candidate_bar.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/timed_repeat.hpp"
#include <algorithm>
#include <string>
#include <vector>

namespace gohan::features::kanji::ime {
namespace {
namespace edit = game::chat::edit;
namespace block = core::input_block;
namespace button = ui::input::button;
namespace service = game::kanji;
constexpr const char *Title = "漢字変換";
constexpr std::uint32_t BeginWaitMs = 1000; // キーボードが入力待ちにならず、依頼が受け取られない時の上限
constexpr int FrameOrder = 40;              // 候補欄を描くメニューの画面（50）より先

// 読みを取る依頼中 / エンジンの変換中 / 候補を表示中。
enum class Phase { Idle, Beginning, Converting, Showing };
Phase phase = Phase::Idle;
core::Signal seen, composition_seen;
unsigned missed = 2, composition_missed = 2;
std::uint16_t hotkey = 0;
bool enabled = false, open = false;
std::uint32_t handled = 0;    // 候補を取った（または取れなかった）対象の指紋
std::uint32_t begun_at = 0;
bool preloaded = false, failed = false; // このチャットで用意を始めた / 用意に失敗した（開き直すまで試さない）
bool shortage_told = false; // このチャットでメモリの不足を知らせた
ui::native_panels::InputGate gate; // 閉じている間・メニューや一覧の間から押されたままの物を、離すまで無視する
bool hot_before = false;
std::uint16_t hot_latched = 0;       // ホットキーで押して、まだ離していないボタン
std::uint16_t previous_directions = 0; // 前のフレームで押されていた左右
std::uint16_t direction = 0;           // いま動かしている向き。候補が出ている間に押し始めた物だけ
bool want_enter = false, want_apply = false, want_confirm = false;
Bar bar;
Keys keys;
Keys::Key want_key = Keys::Key::None;
std::vector<std::u16string> candidates;
std::vector<ui::candidate_bar::Cell> cells;
ui::TimedRepeat repeat({200, 60});
block::Owner owner;

void Dismiss() {
    phase = Phase::Idle;
    want_apply = want_confirm = false;
    bar.Clear();
    cells.clear();
    candidates.clear();
    direction = 0;
    repeat.Reset();
}
void ForgetDirections() { // 入力を見ていない間。離したかどうかが分からないので、押していた事も忘れる
    previous_directions = direction = 0;
    repeat.Reset();
}
void Abort() {
    edit::Cancel();
    Dismiss();
}
void Fail(const service::Report &report) {
    char text[core::limits::MenuText];
    core::TextWriter out(text, sizeof(text));
    if (report.failure == service::Failure::Allocate) {
        out.Append("メモリが足りないため変換できません");
#ifdef GOHAN_DEV
        out.Append("\n空き ").Unsigned(report.free_kib).Append(" / 最大 ").Unsigned(report.largest_kib).Append(" KiB");
#endif
    } else out.Append("変換できません（").Unsigned(static_cast<std::uint32_t>(report.failure)).Append("）");
    menu::PostText(Title, text, true);
}
// 用意に失敗したら、開き直すまで試さない（打つたびに読み込みを繰り返さない）。
// メモリの不足だけは後で空くことがあるので、次の読みで取り直す。先の用意の失敗も知らせない。
void Settled(const service::Report &report) {
    if (report.failure == service::Failure::None || report.failure == service::Failure::Allocate || service::Resident() || failed) return;
    failed = true;
    Fail(report);
}
// 候補を写す。ゲームの書体で描けない候補は出さない。
bool TakeCandidates() {
    const auto *output = service::Candidates();
    if (!output) return false;
    candidates.clear();
    std::vector<float> widths;
    for (std::uint32_t i = 0; i < output->count; ++i) {
        const std::u16string_view text(output->text[i], output->lengths[i]);
        if (text.size() > game::chat::CandidateLimit || !ui::candidate_bar::Drawable(text)) continue;
        candidates.emplace_back(text);
        widths.push_back(ui::candidate_bar::TextWidth(text));
    }
    bar.Set(widths);
    return !candidates.empty();
}
void StepPhase(std::uint32_t now) {
    service::Report report;
    const bool finished = service::Poll(report);
    if (finished) Settled(report);
    if (!preloaded && !failed && !service::Busy()) {
        preloaded = true;
        service::Preload();
    }
    if (edit::TakeReverted()) handled = 0; // 読みへ戻した: 同じ読みでも取り直す
    switch (phase) {
    case Phase::Idle: {
        const auto key = edit::TargetKey();
        if (!key) handled = 0; // 消して同じ字を打ち直した時も取る
        if (failed || service::Busy() || edit::Current() != game::chat::Conversion::State::Idle || !key || key == handled ||
            !edit::Post(edit::Request::Begin)) break;
        handled = key;
        begun_at = now;
        phase = Phase::Beginning;
        break;
    }
    case Phase::Beginning:
        if (edit::Pending()) {
            if (now - begun_at > BeginWaitMs) Abort();
        } else if (edit::BeginResult() != game::chat::Conversion::Start::Ok) {
            Abort();
        } else if (!service::Request(edit::Reading())) {
            handled = 0; // 仕事の途中だった。次のフレームで取り直す
            Abort();
        } else phase = Phase::Converting;
        break;
    case Phase::Converting:
        if (!finished) break;
        if (report.converted && edit::Current() != game::chat::Conversion::State::Idle && TakeCandidates()) {
            phase = Phase::Showing;
            break;
        }
        // 変換できない字の並びは知らせない。
        if (report.failure == service::Failure::Allocate) {
            if (!shortage_told) Fail(report);
            shortage_told = true;
        } else if (!failed && report.failure != service::Failure::None && report.failure != service::Failure::Input &&
                   report.failure != service::Failure::Convert) Fail(report);
        Abort();
        break;
    case Phase::Showing:
        // 確定・後退・字の入力・カーソル移動で終わった。
        if (!edit::Pending() && !want_apply && edit::Current() == game::chat::Conversion::State::Idle) Dismiss();
        break;
    }
}
// キーボードの入力待ちの中で呼ばれる。ホットキーは押した同じフレームにキーボードへも届くので、ここで見て、
// 離すまで送信・取消へ渡さない（同時に押すキーの片方を先に離しても、残りを渡さない）。
bool HotkeyHeld() {
    const auto keys = gate.Filter(ui::input::Read()).buttons;
    const bool hot = hotkey && (keys & hotkey) == hotkey;
    if (hot && !hot_before) {
        want_enter = true;
        hot_latched = hotkey;
    }
    hot_before = hot;
    hot_latched &= keys;
    return hot_latched != 0;
}
void StepInput(const ui::input::Snapshot &pad, std::uint32_t now) {
    const std::uint16_t held = pad.buttons & (button::Left | button::Right);
    const std::uint16_t pressed = held & ~previous_directions;
    previous_directions = held;
    if (phase == Phase::Showing) {
        // 後から押した向きが勝つ（同時なら右）。それを離しても、残った向きでは動かさない。
        if (pressed) direction = pressed & button::Right ? button::Right : button::Left;
        direction &= held;
        if (repeat.Step(direction, now)) {
            bar.Move(direction & button::Right ? 1 : -1);
            want_apply = true;
        }
    }
    const auto key = keys.Touch(pad, edit::Shift(), now);
    if (key != Keys::Key::None) want_key = key;
    // 音は鳴らさない。確定の入力を受けたキーボードが、いつもの音を鳴らす。
    if (bar.Touch(pad, edit::Shift(), now) == Bar::Tap::Confirm && phase == Phase::Showing) want_apply = want_confirm = true;
}
// 候補を入れてから Enter を出す。
void Flush() {
    if (edit::Pending()) return;
    if (want_apply && phase == Phase::Showing && bar.Selected() >= 0) {
        if (edit::PostApply(candidates[std::size_t(bar.Selected())])) want_apply = false;
        return;
    }
    want_apply = false;
    // 字数の上限で読みへ戻した時は確定しない。入る候補を選び直せる。
    if (want_confirm && edit::Applied()) want_enter = true;
    want_confirm = false;
    if (want_enter) {
        if (edit::Post(edit::Request::Enter)) want_enter = false;
        return;
    }
    using Key = Keys::Key;
    if (want_key == Key::None) return;
    const auto request = want_key == Key::Left    ? edit::Request::Left
                         : want_key == Key::Right ? edit::Request::Right
                         : edit::AllSelected()    ? edit::Request::Deselect
                                                  : edit::Request::SelectAll;
    if (edit::Post(request)) want_key = Key::None;
}
void Show() {
    cells.clear();
    if (phase == Phase::Showing) {
        for (int i = 0; i < bar.Count(); ++i) {
            const float x = bar.ScreenX(i), width = bar.At(i).width;
            if (x + width <= float(Bar::Left) || x >= float(Bar::Right)) continue;
            cells.push_back({x, width, candidates[std::size_t(i)], bar.Lit(i)});
        }
    }
    ui::candidate_bar::View view;
    view.shift = edit::Shift();
    view.panel = !edit::PanelExtended();
    view.busy = phase == Phase::Beginning || phase == Phase::Converting;
    view.more_left = phase == Phase::Showing && bar.MoreLeft();
    view.more_right = phase == Phase::Showing && bar.MoreRight();
    view.pressed = keys.Shown();
    view.all_selected = edit::AllSelected();
    view.pictures = edit::KeyPictures();
    view.cells = cells;
    ui::candidate_bar::Show(view);
}
// 欄を隠し、操作を受けない。変換はそのまま残す。遮断の解除は競合すると効かないことがあるので、毎フレーム呼ぶ。
void Suspend() {
    want_enter = false;
    want_key = Keys::Key::None;
    keys.Cancel(false);
    ForgetDirections();
    gate.Block(true);
    gate.Filter(ui::input::Read());
    bar.CancelTouch(false);
    ui::candidate_bar::Hide();
    block::Global().Set(owner, {});
}
void Close() {
    if (open) Abort();
    open = false;
    handled = 0;
    Suspend();
}
void Step() {
    missed = seen.Take() ? 0 : std::min(missed + 1, 2u);
    composition_missed = composition_seen.Take() ? 0 : std::min(composition_missed + 1, 2u);
    edit::Compose(composition_missed < 2);
    const bool now_enabled = missed < 2 && edit::Ready();
    if (now_enabled != enabled) {
        if (!now_enabled) Close();
        enabled = now_enabled;
        edit::Enable(enabled, HotkeyHeld);
    }
    if (!enabled || !game::chat::Open()) {
        if (open) Close();
        else Suspend();
        // 領域を返す。変換の途中なら、終わってから返す。
        if ((preloaded || failed) && service::Release()) preloaded = failed = shortage_told = false;
        return;
    }
    open = true;
    // コマンドの一覧などがキーボードを止めている間は、欄を隠して待つ。
    if (edit::Paused()) {
        begun_at = ui::input::NowMs(); // 止まっている間は、受け取られない時間に数えない
        Suspend();
        return;
    }
    const auto now = ui::input::NowMs();
    StepPhase(now);
    gate.Block(ui::native_panels::PanelInput().Blocked());
    const auto pad = gate.Filter(ui::input::Read());
    if (gate.Blocked()) {
        ForgetDirections();
        keys.Cancel(false);
        bar.CancelTouch(false);
    } else StepInput(pad, now);
    Flush();
    Show();
    // 十字キーをゲームへ渡すと、カーソルが動いて候補が確定してしまう。
    block::Mask mask = phase == Phase::Showing ? block::group::DPad : 0;
    if (bar.Capturing() || keys.Capturing()) mask |= block::part::Touch;
    block::Global().Set(owner, {mask, 0});
}
} // namespace

void Seen(bool, std::uint16_t mask) { hotkey = mask; seen.Set(); }
void SeenComposition(bool, std::uint16_t) { composition_seen.Set(); }
bool Enabled() { return enabled; }
bool Wire() {
    if (block::Global().Acquire("kanji", owner) != block::Result::Ok) return false;
    const auto change = core::frame::Global().Add(Step, FrameOrder);
    if (change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged) return true;
    block::Global().Release(owner);
    return false;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    ui::candidate_bar::Hide();
    block::Global().Release(owner);
}
} // namespace gohan::features::kanji::ime
