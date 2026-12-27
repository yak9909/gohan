#include "features/grass/grass.hpp"
#ifdef GOHAN_DEV
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "features/grass/canvas.hpp"
#include "game/game_sound.hpp"
#include "game/grass.hpp"
#include "game/player.hpp"
#include "game/style_sound.hpp"
#include "game/terrain.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "ui/window_keys.hpp"
#include "grass_layout.hpp"
#include <memory>
#include <new>

namespace gohan::features::grass {
namespace {
namespace block = core::input_block;
namespace button = ui::input::button;
namespace sound = game::sound;
namespace town = game::terrain;
using land::Part;
constexpr const char *Title = "しばふエディター";
constexpr unsigned HoldFrames = 40;                // X の長押し
constexpr int RepeatFirst = 11, RepeatNext = 3;    // 矢印と − ＋ を押し続けた時の間（フレーム）。ゲームの矢印と同じ
constexpr int ScrollSpeed = 5;                     // 十字で動く速さ（画素／フレーム）
constexpr unsigned PreviewFrames = 45;             // 大きさを変えた後、枠を見せる長さ
constexpr float TileSize = 32;                     // 1 マスの長さ（ゲームの座標）
constexpr unsigned ShowEvery = 4;                  // 描いている間、村に反映する間（フレーム）。1 回ごとに、見えている区画の数だけ写す
enum class Phase { Closed, Loading, Open };

struct State { // 開いている間だけ持つ
    Canvas canvas;
    Window window;
    std::array<town::Mark, town::MaxMarks> marks{};
    unsigned mark_count = 0;
    float me_x = 0, me_y = 0;
    bool ask = false; // 確認の窓を出している
    // 触れている間
    Part held = Part::None;
    bool touching = false, inside = false, drawing = false, on_map = false;
    int count = 0;
    float grab = 0;
    land::Cell last;
    unsigned preview = 0, x_frames = 0;
    bool x_done = false;
    // 村に見せている草。けっていせずに閉じる時は、ここから canvas.Saved() へ戻す
    Cells shown{};
    unsigned shown_revision = 0, show_wait = 0;
    bool show_failed = false;
};
Phase phase = Phase::Closed;
std::unique_ptr<State> state;
block::Owner input_owner;
bool wired = false;
ui::native_panels::InputGate gate;
std::uint16_t previous = 0;
unsigned load_id = 0;
// 道具の設定は、閉じても覚えておく。
int size = 3, opacity = 100;
bool erase = false, show_marks = true;

ui::GrassPanel &Panel() { return ui::native_panels::Grass(); }
menu::Result Tell(const char *text, bool bad = true) {
    menu::PostText(Title, text, bad);
    return bad ? menu::Result::Told : menu::Result::Ok;
}
const char *Why(town::Refusal why) {
    using town::Refusal;
    switch (why) {
    case Refusal::NotInTown: return "村の屋外で使ってください";
    case Refusal::Moving: return "部屋の移動が終わってから使ってください";
    case Refusal::Online: return "通信中は使えません";
    case Refusal::Saving: return "セーブが終わってから使ってください";
    default: return "この版では使えません";
    }
}
void Follow() {
    std::array<float, 3> at{};
    if (!game::player::Position(at)) return;
    state->me_x = at[0] / TileSize;
    state->me_y = at[2] / TileSize;
    if (!state->drawing) state->window.Follow(state->me_x, state->me_y); // 描いている間は動かさない
}

struct Job { std::shared_ptr<land::Assets> assets; unsigned id; };
void Loaded(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    if (phase != Phase::Loading || job->id != load_id) return; // 待つ間に閉じた
    phase = Phase::Closed;
    if (job->assets->failure) { Tell(job->assets->failure); return; }
    state.reset(new (std::nothrow) State);
    if (!state) { Tell("メモリが足りません"); return; }
    if (!land::Copy(state->canvas.Now(), state->canvas.Most())) { state.reset(); Tell("しばふの表を読めませんでした"); return; }
    state->canvas.Begin();
    state->shown = state->canvas.Now();
    state->shown_revision = state->canvas.Revision();
    state->window.Begin();
    state->mark_count = town::Marks(state->marks);
    Follow();
    Panel().Content().Prepare(job->assets);
    Panel().Open();
    previous = 0;
    phase = Phase::Open;
}

// 描いた草を、けっていする前から村で見せる。
bool ShowTown(const Cells &to, land::Painted &painted) {
    if (land::Store(state->shown, to, painted) != game::Result::Ok) return false;
    state->shown = to;
    return true;
}
void StepShow() {
    auto &s = *state;
    if (s.show_wait) --s.show_wait;
    if (s.shown_revision == s.canvas.Revision() || (s.drawing && s.show_wait)) return;
    s.shown_revision = s.canvas.Revision();
    s.show_wait = ShowEvery;
    if (land::Painted painted; !ShowTown(s.canvas.Now(), painted) && !s.show_failed) {
        s.show_failed = true;
        Tell("村のしばふを変えられませんでした");
    }
}
void Resize(int step) {
    const int next = std::clamp(size + step, 1, land::MaxBrush);
    if (next == size) { sound::Play(sound::Invalid); return; }
    size = next;
    state->preview = PreviewFrames;
    sound::Play(sound::KeyMove);
}
void Fade(int next, std::uint32_t with) {
    next = std::clamp(next, land::OpacityStep, 100);
    if (next == opacity) return;
    opacity = next;
    sound::Play(with);
}
void Undo(bool all) { sound::Play((all ? state->canvas.UndoAll() : state->canvas.Undo()) ? sound::SelectOff : sound::Invalid); }
// 閉じる。false を返すと、画面が終わる。
bool Leave() {
    sound::Play(sound::Cancel);
    if (!state->canvas.Changed()) return false;
    state->ask = true;
    state->touching = state->inside = false; // 窓の間は、下の画面を触れない
    state->held = Part::None;
    state->x_frames = 0;
    state->x_done = false;
    Panel().Content().Dialog().Open(u"{描|か}いたしばふは、\n<2>{元|もと}に{戻|もど}ります</>。\nこのまま{閉|と}じますか？", u"やめる", u"閉じる");
    return true;
}
void Decide() {
    auto &canvas = state->canvas;
    if (!canvas.Changed()) { sound::Play(sound::Invalid); return; }
    land::Painted painted;
    if (!ShowTown(canvas.Now(), painted) || !land::Keep(canvas.Saved())) { sound::Play(sound::Invalid); Tell("村のしばふを変えられませんでした"); return; }
    sound::Play(game::style_sound::SoundDecide); // 地形エディターの「けってい」と同じ
    canvas.Kept();
    Tell(painted.shown ? "村のしばふを変えました" : "村のしばふを変えました。見た目は、部屋を移ると変わります", false);
}
bool Activate(Part part) {
    switch (part) {
    case Part::Undo: Undo(false); break;
    case Part::Grow: case Part::Erase:
        sound::Play(sound::SelectOn);
        erase = part == Part::Erase;
        break;
    case Part::Marks:
        show_marks = !show_marks;
        sound::Play(show_marks ? sound::SelectOn : sound::SelectOff);
        break;
    case Part::ZoomOut: case Part::ZoomIn: sound::Play(state->window.Zoom(part == Part::ZoomIn ? 1 : -1) ? sound::Decide : sound::Invalid); break;
    case Part::Decide: Decide(); break;
    case Part::Close: return Leave();
    default: break;
    }
    return true;
}
bool Repeats(Part part) { return part == Part::Smaller || part == Part::Larger || part == Part::Less || part == Part::More; }
void Repeat(Part part, bool again) {
    if (part == Part::Smaller || part == Part::Larger) Resize(part == Part::Larger ? 1 : -1);
    else {
        const bool more = part == Part::More;
        Fade(opacity + (more ? land::OpacityStep : -land::OpacityStep), (more ? sound::ScrollDown : sound::ScrollUp) + (again ? 1 : 0));
    }
}
// 描く。地図の外へ出たら途切れ、戻った所から続ける。
void Draw(int x, int y) {
    using namespace land::layout;
    auto &s = *state;
    const int px = x - MapX, py = y - MapY;
    const bool on_map = px >= 0 && py >= 0 && px < MapW && py < MapH;
    if (on_map) {
        const auto at = CellAt(px, py, s.window.Left(), s.window.Top(), s.window.Pixels());
        const int delta = (opacity * 255 + 50) / 100;
        s.canvas.Draw(s.on_map ? s.last : at, at, size, erase ? -delta : delta);
        s.last = at;
    }
    s.on_map = on_map;
}
void StepRail(int x, bool first) {
    const float centre = float(land::layout::BarX) - land::KnobAt(opacity);
    if (first) {
        constexpr float Reach = 15; // つまみの半分の幅
        const bool held = std::abs(float(x) - centre) <= Reach;
        state->grab = held ? float(x) - centre : 0;
        sound::Play(held ? sound::ScrollGrab : sound::ScrollTrack);
    }
    Fade(land::OpacityAt(float(x) - state->grab), sound::RangeStep);
}
// 確認の窓。false を返すと、画面が終わる。
bool StepQuestion(const ui::input::Snapshot &pad) {
    using Answer = game::Dialog::Answer;
    auto &dialog = Panel().Content().Dialog();
    dialog.SetInput(ui::WindowKeys(pad), pad.touching, pad.x, pad.y);
    const auto answer = dialog.TakeAnswer();
    if (answer != Answer::None) {
        state->ask = false;
        gate.Filter(ui::input::Read(), true); // 窓が消える間に触れた指は、離すまで使わない
    }
    return answer != Answer::Yes;
}
bool StepTouch(const ui::input::Snapshot &pad) {
    auto &s = *state;
    if (pad.touching) {
        const auto under = land::HitTest(pad.x, pad.y);
        const bool first = !s.touching;
        if (first) {
            s.touching = true;
            s.held = under;
            s.inside = s.on_map = false;
            if (under == Part::Map) { s.drawing = true; s.preview = 0; s.canvas.Press(); }
        }
        if (s.drawing) { Draw(pad.x, pad.y); return true; }
        if (s.held == Part::Rail) { StepRail(pad.x, first); return true; }
        const bool on = s.held != Part::None && under == s.held, entered = on && !s.inside;
        s.inside = on;
        if (!on || !Repeats(s.held)) return true;
        if (entered) { s.count = RepeatFirst; Repeat(s.held, false); }
        else if (--s.count <= 0) { s.count = RepeatNext; Repeat(s.held, true); }
        return true;
    }
    if (!s.touching) return true;
    const auto part = s.held;
    const bool decided = s.inside && !Repeats(part);
    if (s.drawing) s.canvas.Release();
    s.touching = s.inside = s.drawing = false;
    s.held = Part::None;
    return decided ? Activate(part) : true;
}
bool StepButtons(const ui::input::Snapshot &pad, std::uint16_t pressed) {
    auto &s = *state;
    if (s.ask) return true; // 同じフレームのタッチで、窓を出した
    if (s.drawing) return true; // 描いている間は、地図も草も動かさない
    if (pressed & button::B) return Activate(Part::Close);
    if (pressed & button::Y) sound::Play(s.window.Home() ? sound::Decide : sound::Invalid);
    // X: 離した時に 1 筆、押し続けたら全部。
    if (pad.buttons & button::X) {
        if (++s.x_frames == HoldFrames) { s.x_done = true; Undo(true); }
    } else {
        if (s.x_frames && !s.x_done) Undo(false);
        s.x_frames = 0;
        s.x_done = false;
    }
    const auto way = [&](std::uint16_t plus, std::uint16_t minus) { return (bool(pad.buttons & plus) - bool(pad.buttons & minus)) * ScrollSpeed; };
    if (const int dx = way(button::Right, button::Left), dy = way(button::Down, button::Up); dx || dy) s.window.Push(dx, dy);
    return true;
}
void Publish() {
    auto &s = *state;
    land::View v;
    v.cells = s.canvas.Share();
    v.revision = s.canvas.Revision();
    v.pixels = s.window.Pixels();
    v.left = s.window.Left();
    v.top = s.window.Top();
    v.marks = s.marks;
    v.mark_count = s.mark_count;
    v.show_marks = show_marks;
    v.me_x = s.me_x;
    v.me_y = s.me_y;
    if (s.preview) --s.preview;
    v.brush = (s.drawing && s.on_map) || s.preview;
    v.at = s.drawing ? s.last : CellAt(Window::Width / 2, Window::Height / 2, v.left, v.top, v.pixels);
    v.size = size;
    v.opacity = opacity;
    v.erase = erase;
    v.decide = s.canvas.Changed();
    if (s.touching && (s.inside || s.held == Part::Rail)) v.pressed = s.held;
    Panel().Content().Set(v);
}

void Close() {
    if (phase == Phase::Open) {
        Panel().Close();
        // けっていしていない分は、最後に決めた草へ戻す。
        if (land::Painted painted; state->shown != state->canvas.Saved() && !ShowTown(state->canvas.Saved(), painted)) Tell("しばふを元に戻せませんでした");
    }
    phase = Phase::Closed;
    state.reset(); // 画面が片付くまでに要る草の表は、画面の側が持っている
    if (wired) block::Global().Set(input_owner, {0, 0});
}
menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    if (const auto why = town::Ready(); why != town::Refusal::None) return Tell(Why(why));
    if (!land::Ready()) return Tell("ここにはしばふの表がありません");
    if (phase != Phase::Closed || !Panel().Drained()) return Tell("前回の片付けが終わっていません。もう一度開いてください");
    auto assets = std::make_shared<land::Assets>();
    if (!town::Read(assets->map)) return Tell("村の地形を読めませんでした");
    for (unsigned i = 0; i < town::Cells; ++i) assets->names[i] = town::Name(assets->map[i]);
    gate.Filter(ui::input::Read(), true); // 開いた時に押していたボタンとタッチは、離すまで使わない
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job{std::move(assets), ++load_id});
    if (!job || !core::jobs::Submit({job.get(), [](void *p) { land::Load(*static_cast<Job *>(p)->assets); }, Loaded, [](void *p) { delete static_cast<Job *>(p); }})) return menu::Result::Busy;
    job.release();
    phase = Phase::Loading;
    menu::PostText(Title, "読み込んでいます");
    return menu::Result::Ok;
}
bool Step() {
    if (phase == Phase::Closed) { Close(); return false; }
    // 歩く・走るのに使う物だけ、ゲームへ渡す。
    constexpr block::Mask Walk = block::part::SlidePad | block::part::L | block::part::R;
    const bool walking = phase == Phase::Open && !state->ask;
    block::Global().Set(input_owner, {block::group::Everything & ~(walking ? Walk : 0u), 0});
    const auto pad = gate.Filter(ui::input::Read(), ui::native_panels::PanelInput().Blocked());
    const std::uint16_t pressed = pad.buttons & ~previous;
    previous = pad.buttons;
    bool stay = true;
    if (phase == Phase::Loading) stay = !(pressed & button::B);
    else if (const char *why = Panel().Content().Failure(); *why) {
        Tell(why);
        stay = false;
    } else if (town::Ready() != town::Refusal::None || !land::Ready()) { // 部屋を離れた・通信が始まった
        Tell(state->canvas.Changed() ? "村の屋外を離れたので閉じました。けっていしていないしばふは、元に戻します" : "村の屋外を離れたので閉じました");
        stay = false;
    } else {
        Follow();
        if (Panel().Content().Live()) stay = state->ask ? StepQuestion(pad) : StepTouch(pad) && StepButtons(pad, pressed);
        if (stay) { StepShow(); Publish(); }
    }
    if (!stay) Close();
    return stay;
}

bool Wire() {
    wired = block::Global().Acquire("grass editor", input_owner) == block::Result::Ok;
    return wired;
}
void Shutdown() {
    Close();
    if (wired) block::Global().Release(input_owner);
    wired = false;
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::DevGrassEditor, menu::Mode{.open = Open, .step = Step, .close = Close})};
const core::Feature feature{"grass", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::grass
#endif
