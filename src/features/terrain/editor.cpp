#include "features/terrain/editor.hpp"
#ifdef GOHAN_DEV
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "features/terrain/apply.hpp"
#include "features/terrain/editor_rules.hpp"
#include "game/field_camera.hpp"
#include "game/field_view.hpp"
#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/style_sound.hpp"
#include "game/town_buildings.hpp"
#include "menu/notice.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "ui/timed_repeat.hpp"
#include "ui/window_keys.hpp"
#include <cstdlib>
#include <memory>
#include <new>

namespace gohan::features::terrain::editor {
namespace {
namespace button = ui::input::button;
namespace sound = game::sound;
using land::Target;
constexpr const char *Title = "地形エディター";
constexpr unsigned HoldFrames = 40; // X の長押し
constexpr int DragStart = 10, DragRow = 40;
constexpr int LookAngle = 50; // 1 区画の左右の端までが映る画角。元は 22
enum class Phase { Closed, Loading, Open };
enum class Ask { None, Caution, Discard };
Phase phase = Phase::Closed;
Ask asking = Ask::None;
core::input_block::Owner input_owner;
bool wired = false, hand = false, dragging = false, held_x = false, kept = false;
ui::native_panels::InputGate gate;
ui::TimedRepeat repeat;
std::uint16_t previous = 0, wanted = 0;
unsigned x_frames = 0, load_id = 0;
Hold hold;
float grab = 0, knob_row = 0;
bool touching = false;
int touch_y = 0, drag_row = 0;
Session session;
std::array<land::Mark, land::MaxMarks> marks{};
unsigned mark_count = 0;

// 選んだ区画を、上画面で見せる。カメラを借りられない時は、下画面だけで続ける。
bool looking = false;
int camera_owner = 0;
void LookTarget(float (&out)[3]) {
    constexpr float Acre = 512, South = 32; // 斜めに見下ろすので、少し手前を見ると区画の真ん中が画面の中央に来る
    const unsigned cell = unsigned(session.Cell());
    const float centre[3] = {(float(cell % land::Width) + .5f) * Acre, 0, (float(cell / land::Width) + .5f) * Acre};
    out[0] = centre[0];
    out[1] = reinterpret_cast<float (*)(const float *, unsigned)>(game::generated::Field_GetGroundHeightAtWorld_addr)(centre, 0);
    out[2] = centre[2] + South;
}
void Look() {
    if (looking || !game::field_camera::Available() || !game::field_camera::Acquire(&camera_owner, LookTarget, false)) return;
    looking = true;
    game::field_view::SetLook(LookAngle);
}
void LookAway() {
    if (!looking) return;
    looking = false;
    game::field_view::SetLook(0);
    game::field_camera::Release(&camera_owner);
}
ui::TerrainPanel &Panel() { return ui::native_panels::Terrain(); }
menu::Result Tell(const char *text, bool bad = true) {
    menu::PostText(Title, text, bad);
    return bad ? menu::Result::Told : menu::Result::Ok;
}
struct Job { std::shared_ptr<land::Assets> assets; unsigned id; };
bool Start(std::shared_ptr<const land::Assets> assets) {
    land::Map map;
    if (!land::Read(map)) return false;
    session.Begin(map, *assets);
    preview::Begin(map, assets->bytes);
    kept = false;
    marks = {};
    mark_count = land::Marks(marks);
    Panel().Content().Prepare(std::move(assets)); // 持つのは画面だけ。閉じると返る（約 450 KB あり、残すと漢字変換の領域が取れない）
    Panel().Open();
    asking = Ask::None;
    hold = {};
    touching = dragging = hand = held_x = false;
    previous = 0;
    phase = Phase::Open;
    return true;
}
void Loaded(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    if (phase != Phase::Loading || job->id != load_id) return; // 待つ間に閉じた
    if (job->assets->failure) {
        Tell(job->assets->failure);
        phase = Phase::Closed;
        return;
    }
    if (!Start(job->assets)) {
        Tell("村の地形を読めませんでした");
        phase = Phase::Closed;
    }
}
void Question(Ask what, std::u16string_view text, std::u16string_view yes) {
    asking = what;
    touching = dragging = held_x = false; // 窓の間は、下の画面を触れない
    x_frames = 0;
    hold = {};
    Panel().Content().Dialog().Open(text, u"やめる", yes);
}
// 今の区画を number に替える。聞く事があれば、先に窓を出す。
void Put(int number) {
    if (number < 0) return;
    if (std::uint16_t(number) == session.Now()[std::size_t(session.Cell())]) return;
    if (const unsigned why = session.Asks(std::uint16_t(number), land::Kind)) {
        wanted = std::uint16_t(number);
        sound::Play(sound::Decide);
        Question(Ask::Caution, why & land::Passage ? u"この{区画|くかく}は、ゲームが\n<2>{位置|いち}の{計算|けいさん}</>に{使|つか}っています。\n{替|か}えますか？"
                                                   : u"この{区画|くかく}は、ゲームが\n<2>{海|うみ}の{向|む}き</>を{決|き}めるのに{使|つか}います。\n{替|か}えますか？", u"替える");
        return;
    }
    if (session.Put(std::uint16_t(number))) sound::Play(sound::Put);
}
void Undo(bool all) { sound::Play((all ? session.UndoAll() : session.Undo()) ? sound::SelectOff : sound::Invalid); }
// 閉じる。false を返すと、画面が終わる。
bool Leave() {
    sound::Play(sound::Cancel);
    if (!session.Changed()) return false;
    Question(Ask::Discard, u"{替|か}えた{区画|くかく}は、\n<2>{元|もと}に{戻|もど}ります</>。\nこのまま{閉|と}じますか？", u"閉じる");
    return true;
}
bool Activate(Target t) {
    auto &board = Panel().Content();
    board.Decided(t);
    switch (t.kind) {
    case Target::Tab:
        sound::Play(sound::TabOpen);
        session.Show(land::Tab(t.index));
        break;
    case Target::Cell:
        sound::Play(sound::SelectOn);
        session.Select(t.index);
        Look();
        break;
    case Target::Choice: Put(session.Number(t.index)); break;
    case Target::Cancel: return Leave();
    case Target::Decide: {
        if (!session.Changed()) { sound::Play(sound::Invalid); break; }
        if (session.Percent() > 100) { sound::Play(sound::Invalid); Tell("容量が100%を超えています。川や海岸の区画を減らしてください"); break; }
        sound::Play(game::style_sound::SoundDecide); // HHD 式スタイル変更の「けってい」と同じ
        preview::Want(session.Now());
        preview::Keep();
        kept = true;
        return false;
    }
    default: break;
    }
    return true;
}
// 確認の窓。false を返すと、画面が終わる。
bool StepQuestion(const ui::input::Snapshot &pad) {
    using Answer = game::Dialog::Answer;
    auto &dialog = Panel().Content().Dialog();
    dialog.SetInput(ui::WindowKeys(pad), pad.touching, pad.x, pad.y);
    const auto answer = dialog.TakeAnswer();
    if (answer == Answer::None) return true;
    gate.Filter(ui::input::Read(), true); // 窓が消える間に触れた指は、離すまで使わない
    const auto was = asking;
    asking = Ask::None;
    if (answer != Answer::Yes) return true;
    if (was == Ask::Discard) return false;
    session.Agree();
    Put(wanted);
    return true;
}
void ScrollTo(int row) {
    const int before = session.Row();
    session.Scroll(row);
    if (session.Row() != before) sound::Play(sound::RangeStep);
}
void StepArrow(bool up) {
    const int before = session.Row();
    session.Scroll(before + (up ? -1 : 1));
    if (session.Row() != before) sound::Play((up ? sound::ScrollUp : sound::ScrollDown) + (hold.again ? 1 : 0));
}
// つまみ。掴んだ所を保って指を追い、離すと近い行に合う。溝に触れた時は、つまみがそこへ来る。
void StepKnob(int y, bool first) {
    const auto knob = session.Knob();
    const float at = land::BarHeight(y);
    if (first) {
        const float row = float(session.Row());
        const bool held = knob.Holds(at, row);
        grab = held ? at - knob.Centre(row) : 0;
        sound::Play(held ? sound::ScrollGrab : sound::ScrollTrack);
    }
    knob_row = knob.RowAt(at - grab);
    ScrollTo(int(knob_row));
}
bool StepTouch(const ui::input::Snapshot &pad) {
    if (pad.touching) {
        const auto under = land::HitTest(pad.x, pad.y);
        const bool first = !touching;
        if (first) {
            touching = true;
            dragging = hand = false;
            touch_y = pad.y;
            drag_row = session.Row();
            const bool bar = under.kind == Target::Up || under.kind == Target::Down || under.kind == Target::Rail;
            hold.Begin(bar && !session.LastRow() ? Target{} : under); // 送る物が無い時は、棒は出ていない
        }
        const bool arrow = hold.Step(under);
        if (hold.target.kind == Target::Rail) StepKnob(pad.y, first);
        else if (arrow) StepArrow(hold.target.kind == Target::Up);
        else if (hold.target.kind == Target::Choice && (dragging || std::abs(pad.y - touch_y) >= DragStart)) {
            dragging = true;
            ScrollTo(drag_row + (touch_y - pad.y + (pad.y < touch_y ? DragRow / 2 : -DragRow / 2)) / DragRow);
        }
        return true;
    }
    if (!touching) return true;
    touching = false;
    const auto t = hold.target;
    const bool inside = hold.inside;
    hold = {};
    if (t.kind == Target::Rail) {
        if (knob_row - float(session.Row()) > .5f) ScrollTo(session.Row() + 1);
        return true;
    }
    if (dragging || !inside || t.kind == Target::Up || t.kind == Target::Down) return true;
    return Activate(t);
}
bool StepButtons(const ui::input::Snapshot &pad, std::uint16_t pressed) {
    if (asking != Ask::None) return true; // 同じフレームのタッチで、窓を出した
    if (pressed & button::B) return Activate({Target::Cancel, 0});
    if (pressed & (button::L | button::R)) {
        sound::Play(sound::TabOpen);
        session.Turn(pressed & button::R ? 1 : -1);
    }
    if (pressed & button::A) {
        hand = true;
        if (const int next = session.Next(); next >= 0) Put(next);
        else sound::Play(sound::Invalid);
    }
    // X: 離した時に 1 つ、押し続けたら全部。
    if (pad.buttons & button::X) {
        if (++x_frames == HoldFrames) { held_x = true; Undo(true); }
    } else {
        if (x_frames && !held_x) Undo(false);
        x_frames = 0;
        held_x = false;
    }
    const std::uint16_t way = pad.buttons & (button::Up | button::Down | button::Left | button::Right);
    if (repeat.Step(way, ui::input::NowMs())) {
        const int before = session.Cell();
        hand = true;
        session.Move(bool(way & button::Right) - bool(way & button::Left), bool(way & button::Down) - bool(way & button::Up));
        if (session.Cell() != before) { sound::Play(sound::CarryStep); Look(); }
    }
    return true;
}
void Publish() {
    land::View v;
    session.Fill(v);
    v.marks = marks;
    v.mark_count = mark_count;
    v.hand = hand;
    if (touching && !dragging && (hold.inside || hold.target.kind == Target::Rail)) v.pressed = hold.target;
    if (v.pressed.kind == Target::Rail) v.row = knob_row;
    Panel().Content().Set(v);
}
} // namespace

bool Wire() {
    if (!wired) wired = core::input_block::Global().Acquire("terrain editor", input_owner) == core::input_block::Result::Ok;
    return wired;
}
void Shutdown() {
    Close();
    if (wired) core::input_block::Global().Release(input_owner);
    wired = false;
}
menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    if (preview::Busy()) return Tell("前の地形の片付けが終わっていません。少し待ってから開いてください");
    if (const auto why = land::Ready(); why != land::Refusal::None) return Tell(Text(why));
    if (phase != Phase::Closed || !Panel().Drained()) return Tell("前回の片付けが終わっていません。もう一度開いてください");
    gate.Filter(ui::input::Read(), true); // 開いた時に押していたボタンとタッチは、離すまで使わない
    phase = Phase::Loading;
    auto fresh = std::make_shared<land::Assets>();
    for (unsigned n = 0; n < land::Numbers; ++n) fresh->names.emplace_back(land::Name(std::uint16_t(n)));
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job{std::move(fresh), ++load_id});
    if (job && core::jobs::Submit({job.get(), [](void *p) { land::Load(*static_cast<Job *>(p)->assets); }, Loaded, [](void *p) { delete static_cast<Job *>(p); }})) {
        job.release();
        menu::PostText(Title, "読み込んでいます");
        return menu::Result::Ok;
    }
    phase = Phase::Closed;
    return menu::Result::Busy;
}
void Close() {
    LookAway();
    if (phase == Phase::Open) {
        Panel().Close();
        if (!kept) preview::Cancel(); // けっていしていなければ、開いた時の地形へ戻す
    }
    phase = Phase::Closed;
    asking = Ask::None;
    if (wired) core::input_block::Global().Set(input_owner, {0, 0});
}
bool Step() {
    if (phase == Phase::Closed) { Close(); return false; }
    core::input_block::Global().Set(input_owner, {core::input_block::group::Everything, 0});
    const auto pad = gate.Filter(ui::input::Read(), ui::native_panels::PanelInput().Blocked());
    const std::uint16_t pressed = pad.buttons & ~previous;
    previous = pad.buttons;
    bool stay = true;
    if (phase == Phase::Loading) stay = !(pressed & button::B);
    else if (const char *why = Panel().Content().Failure(); *why) {
        Tell(why);
        stay = false;
    } else if (const auto why = land::Changing() ? land::Refusal::None : land::Ready(); why != land::Refusal::None) { // 部屋を離れた・通信が始まった
        Tell(session.Changed() ? "続けられなくなったので閉じました。替えた区画は、元に戻します" : Text(why));
        stay = false;
    } else if (Panel().Content().Live()) {
        stay = asking != Ask::None ? StepQuestion(pad) : StepTouch(pad) && StepButtons(pad, pressed);
    }
    if (stay && looking) game::field_camera::Step();
    if (stay && phase == Phase::Open) { preview::Want(session.Now()); Publish(); }
    if (!stay) Close();
    return stay;
}
} // namespace gohan::features::terrain::editor
#endif
