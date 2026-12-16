#include "game/room_catalog.hpp"
#include "core/input_block.hpp"
#include "game/editor_fade.hpp"
#include "game/game_sound.hpp"
#include "game/indoor_module.hpp"
#include "game/item_names.hpp"
#include "game/room_catalog_window.hpp"
#include "game/room_place.hpp"
#include "game/sd_file.hpp"
#include <memory>
#include <new>

namespace gohan::game::room_catalog {
namespace {
namespace part = core::input_block::part;
namespace module = indoor_module;
using Kind = room_items::Window;
constexpr std::size_t TopLimit = 0x40000, ArcLimit = 0x100000;
constexpr unsigned TopCommands = 0x2000;
constexpr std::uint8_t TopPriority = 6; // ゴミ箱・置いてあるチップと同じ
constexpr std::uint32_t TopSpare = 0x8000;
constexpr unsigned RetireFrames = 3, RetryFrames = 30, DecisionLimit = 600;
constexpr unsigned FadeSteps = 6;
// ハッピーホームデザイナーの音の代わり。
constexpr std::uint32_t SoundCell = 0x01000399, SoundPlaced = 0x0100038F, SoundTab = 0x0100046B, SoundTabOk = 0x0100046C;
constexpr std::uint32_t SoundKind = 0x01000413, SoundOpen = 0x010003C2, SoundNext = 0x0100039C, SoundPrevious = 0x0100039D;
constexpr std::uint32_t SoundSlide = 0x0100046A, SoundBack = 0x01000391;

struct TopTab { Kind kind; const char *node; Rect rect; };
constexpr TopTab TopTabs[] = {
    {Kind::Furniture, "u01", {52, 0, 106, 27}},
    {Kind::Wall, "u02", {106, 0, 160, 27}},
    {Kind::Surface, "u04", {0, 0, 52, 27}},
};
constexpr unsigned TopCount = 3;

SdFile top_file("hhd_catalog_top.arc", TopLimit), items_file("hhd_items.bin", room_items::FileLimit);
SdFile window_file("hhd_catalog.arc", ArcLimit);
room_items::Table table;
bool table_broken = false;
RoomIcons icons;

// 上段のタブ。模様替えの画面が出ている間ずっと組んでおく。
struct Top {
    lyt::Arc arc;
    lyt::ArcLayout layout;
    lyt::GroupAnim in, out;
    Button buttons[TopCount];
    bool leaving = false;
    bool Build() {
        const auto &file = top_file.Data();
        const auto bytes = std::uint32_t(file.size) + TopSpare;
        if (!file || !heap::LayoutRoom() || !heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, bytes) || !arc.Copy(file.data.get(), file.size) ||
            !layout.Build(arc, "hhd_catalog_top.bclyt", TopCommands, TopPriority) || !in.Load(arc, "hhd_catalog_top_in.bclan") ||
            !out.Load(arc, "hhd_catalog_top_out.bclan"))
            return false;
        for (unsigned i = 0; i < TopCount; ++i) {
            buttons[i].Setup(arc, layout, "hhd_catalog_top", TopTabs[i].node, true, false);
            buttons[i].PlayLoop();
        }
        return in.Bind(layout, "G_InOut");
    }
    void Leave() {
        leaving = true;
        out.Bind(layout, "G_InOut");
    }
    void Rest() {
        for (auto &button : buttons) {
            button.Rest();
            button.PlayLoop();
        }
    }
    void Step() {
        (leaving ? out : in).Step();
        for (auto &button : buttons) button.Step();
    }
};

enum class Stage { Idle, Live, Retiring };
enum class State { Closed, Loading, Opening, Open, Closing };
bool wired = false, enabled = false, build_failed = false;
Stage stage = Stage::Idle;
State state = State::Closed;
std::unique_ptr<Top> top;
std::unique_ptr<Window> window; // 閉じた後も、描き終わるまで数フレーム残る
unsigned now = 0, wait_frames = 0, window_wait = 0, fade = FadeSteps;
Kind kind = Kind::Furniture, last_kind = Kind::Furniture; // 開いている窓と、最後に開けた窓（X で開く。画面を閉じても覚えている）
Spot spots[TopCount]; // 窓ごとに見ていた所。画面を閉じると忘れる
struct Decision { // 決めた品。窓の資源を返し終えてから部屋へ出す
    bool active = false, floor = false;
    Kind kind = Kind::Furniture;
    std::uint16_t id = 0;
    std::uintptr_t editor = 0;
    unsigned frames = 0;
} decision;
// 押しているボタン。
Hit press = Hit::None;
unsigned press_index = 0;
bool touch_before = false, top_touch = false, others = false;
std::uint16_t keys_before = 0;
float touch_x = 0, touch_y = 0; // 離したフレームは、最後に触れていた点を使う

unsigned TopIndex(Kind which) {
    for (unsigned i = 0; i < TopCount; ++i) if (TopTabs[i].kind == which) return i;
    return 0;
}
bool WindowShown() { return state == State::Opening || state == State::Open || state == State::Closing; }
Button *Pressed(Hit hit, unsigned index) { return hit == Hit::Top ? &top->buttons[index] : window ? window->At(hit, index) : nullptr; }

void BeginClose(bool at_once) {
    spots[TopIndex(kind)] = window->Remember();
    window->Close(at_once);
    press = Hit::None;
    state = at_once ? State::Closed : State::Closing;
    if (at_once) top->Rest();
}
void FailOpen(Output &out, Notice notice) {
    window.reset();
    window_file.Drop();
    sound::Play(sound::Invalid);
    state = State::Closed;
    top->Rest();
    out.notice = notice;
}
void Open(unsigned index) {
    auto &button = top->buttons[index];
    if (TopTabs[index].kind == Kind::Surface && !room_place::SurfaceAvailable()) {
        sound::Play(sound::Invalid);
        button.Unselect(false, true);
        return;
    }
    button.Decide();
    sound::Play(SoundOpen);
    kind = TopTabs[index].kind;
    window_wait = 0;
    window_file.Want(Window::ArcName(kind));
    state = State::Loading;
}
void DecideCell(unsigned cell) {
    const auto *item = window->ItemAt(cell);
    if (!item) return;
    if (decision.active || room_place::Busy()) {
        sound::Play(sound::Invalid);
        return;
    }
    decision = {true, window->TabIndex() == 1, kind, item->id, module::Editor(), 0};
    window->At(Hit::Cell, cell)->Decide();
    // 家具はすぐ掴めるよう、窓を閉じる動きを待たない。
    BeginClose(kind != Kind::Surface);
}
void Decide(Hit hit, unsigned index) {
    switch (hit) {
    case Hit::Top: return Open(index);
    case Hit::Tab:
        sound::Play(SoundTabOk);
        if (index != window->TabIndex()) window->SelectTab(index);
        window->At(hit, index)->Decide();
        return;
    case Hit::Kind:
        sound::Play(SoundKind);
        return window->SelectKind(index);
    case Hit::Back:
        sound::Play(SoundBack);
        window->At(hit, index)->Decide();
        return BeginClose(false);
    case Hit::Cell: return DecideCell(index);
    default: return;
    }
}
Hit Test(unsigned &index) {
    index = 0;
    if (state == State::Open) return window->Test(touch_x, touch_y, index);
    if (state != State::Closed || !fade) return Hit::None;
    for (; index < TopCount; ++index) if (TopTabs[index].rect.Has(touch_x, touch_y)) return Hit::Top;
    return Hit::None;
}
void TouchDown() {
    press = Test(press_index);
    if (press == Hit::Top) top_touch = true;
    if (press == Hit::Cell || press == Hit::Grid) window->Slider().TouchStart(touch_x);
    auto *button = Pressed(press, press_index);
    if (!button) return;
    button->Press();
    sound::Play(press == Hit::Cell ? SoundCell : SoundTab);
    if (press == Hit::Cell) window->ShowName(press_index);
}
// 決めずに、押した見た目・吹き出し・引きかけの送りを戻す。
void CancelPress() {
    if (press == Hit::None) return;
    if (press == Hit::Cell || press == Hit::Grid) window->Slider().Restore(window->Slider().Position());
    if (press == Hit::Cell) window->HideName();
    if (auto *button = Pressed(press, press_index)) {
        if (press == Hit::Tab && press_index == window->TabIndex()) button->Selected(true);
        else button->Unselect(press == Hit::Kind && int(press_index) == window->Kind(), press == Hit::Top);
    }
    press = Hit::None;
}
void TouchHeld() {
    if (press == Hit::Cell || press == Hit::Grid) {
        if (window->Slider().TouchMove(touch_x) && press == Hit::Cell) { // 引き始めた。決めない
            Pressed(press, press_index)->Unselect(false, false);
            window->HideName();
            press = Hit::Grid;
        }
        return;
    }
    unsigned index;
    if (press == Hit::None || (Test(index) == press && index == press_index)) return;
    CancelPress(); // 外れた
}
void TouchUp() {
    const auto hit = press;
    press = Hit::None;
    if (hit == Hit::Cell || hit == Hit::Grid) window->Slider().TouchEnd();
    if (hit == Hit::None || hit == Hit::Grid) return;
    unsigned index;
    if (hit == Hit::Cell && (Test(index) != Hit::Cell || index != press_index)) {
        Pressed(hit, press_index)->Unselect(false, false);
        window->HideName();
        return;
    }
    Decide(hit, press_index);
}
void StepInput(const Input &in) {
    const auto pressed = std::uint16_t(in.buttons & ~keys_before);
    keys_before = in.buttons;
    if (in.others) {
        touch_before = in.touching;
        CancelPress();
        return;
    }
    if (state == State::Closed && (pressed & part::X)) Open(TopIndex(last_kind));
    if (state == State::Loading && (pressed & part::B)) { // 前の家具の用意が長引くこともあるので、待つのをやめられる
        sound::Play(SoundBack);
        window_file.Drop();
        state = State::Closed;
        top->Rest();
    }
    if (state == State::Loading || state == State::Opening) { // 出てくるまで受け付けない
        touch_before = in.touching;
        press = Hit::None;
        return;
    }
    if (in.touching) {
        touch_x = float(in.x);
        touch_y = float(in.y);
    }
    if (in.touching && !touch_before) TouchDown();
    else if (in.touching) TouchHeld();
    else if (touch_before) TouchUp();
    touch_before = in.touching;
    if (!in.touching) top_touch = false;
    if (top_touch) module::CancelRangeTouch(); // ゲームが先に受け取った分も消す
    if (state != State::Open) return;
    if ((pressed & part::L) && window->Slider().RequestStep(true)) sound::Play(SoundPrevious);
    if ((pressed & part::R) && window->Slider().RequestStep(false)) sound::Play(SoundNext);
    if (pressed & part::B) {
        sound::Play(SoundBack);
        BeginClose(false);
    }
}

void StepWindow(Output &out) {
    switch (state) {
    case State::Closed:
    case State::Loading:
        // 閉じた窓は毎回返す。描き終わるのを待ってから。
        if (window) {
            if (++window_wait >= RetireFrames) {
                window.reset();
                window_wait = 0;
            }
            return;
        }
        // 開き直しは、決めた品とそのチップの確保が済んでから。
        if (state == State::Closed || top->leaving || decision.active || room_place::Busy()) return;
        if (window_file.GetState() == SdFile::State::Failed) return FailOpen(out, Notice::File);
        if (window_file.GetState() != SdFile::State::Ready) return;
        window.reset(new (std::nothrow) Window(table, icons, kind));
        if (const auto fault = window ? window->Build(window_file.Data(), spots[TopIndex(kind)], now) : Fault::Memory; fault != Fault::None)
            return FailOpen(out, fault == Fault::Memory ? Notice::Memory : Notice::Layout);
        window_file.Drop();
        state = State::Opening;
        last_kind = kind;
        return;
    case State::Opening:
        if (window->Opened()) state = State::Open;
        return;
    case State::Closing:
        if (!window->Closed()) return;
        state = State::Closed;
        top->Rest();
        return;
    case State::Open: return;
    }
}
void StepDecision() {
    if (!decision.active || window) return;
    const auto editor = module::Editor();
    if (top->leaving || !editor || editor != decision.editor || ++decision.frames > DecisionLimit) {
        decision = {};
        return;
    }
    if (!module::EditorNeutral()) return;
    decision.active = false;
    bool ok = room_place::HeapRoom();
    if (ok && decision.kind == Kind::Surface) ok = room_place::SetSurface(decision.id, decision.floor); // 音はゲームが鳴らす
    else if (ok) {
        ok = room_place::Place(decision.id, decision.kind == Kind::Wall);
        if (ok) sound::Play(SoundPlaced);
    }
    if (!ok) sound::Play(sound::Invalid);
}
void ReleaseAll() {
    editor_fade::Clear();
    fade = FadeSteps;
    window.reset();
    top.reset();
    window_file.Drop();
    decision = {};
    for (auto &spot : spots) spot = {};
    state = State::Closed;
    press = Hit::None;
    window_wait = 0;
}
void StepLive(const Input &in, bool want, Output &out) {
    if (!want && !top->leaving) {
        if (state == State::Open || state == State::Opening) BeginClose(false);
        top->Leave();
    }
    if (!top->leaving) StepInput(in);
    StepWindow(out);
    StepDecision();
    if (state == State::Open) {
        window->Slider().Step();
        if (window->FollowPage()) sound::Play(kind == Kind::Surface ? SoundSlide : SoundKind);
        if (!window->HeapLeft()) BeginClose(true); // 開いている間に空きが減った
    }
    if (WindowShown()) {
        window_wait = 0;
        window->UpdateGrid(now);
        window->StepMotions();
    }
    top->Step();
    if (top->leaving) {
        editor_fade::Clear();
        fade = FadeSteps;
        if (top->out.Done() && (state == State::Closed || state == State::Loading)) { // ここから描かない
            stage = Stage::Retiring;
            wait_frames = 0;
            return;
        }
    } else {
        if (state != State::Closed) { if (fade) --fade; }
        else if (fade < FadeSteps) ++fade;
        editor_fade::Set(module::Editor(), top->layout.Node(), std::uint8_t(fade * 255u / FadeSteps));
    }
    top->layout.Commit(1);
    if (WindowShown()) window->Draw();
}
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    auto result = room_place::Wire();
    if (result == Result::Ok) result = editor_fade::Wire();
    wired = result == Result::Ok;
    return result;
}
void RequestResources() {
    top_file.Request();
    if (!table) {
        table_broken = false;
        items_file.Request();
    }
    icons.Request();
    items::SharedNames().Request();
}
Resources ResourceState() {
    if (top_file.GetState() == SdFile::State::Failed || items_file.GetState() == SdFile::State::Failed || table_broken ||
        icons.GetState() == RoomIcons::State::Failed)
        return Resources::Failed;
    return top_file.GetState() == SdFile::State::Ready && table && icons.GetState() == RoomIcons::State::Ready ? Resources::Ready
                                                                                                             : Resources::Loading;
}
void Enable(bool on) {
    enabled = on && wired;
    build_failed = false;
}
bool Enabled() { return enabled; }
Output Step(const Input &in) {
    Output out;
    if (!wired) return out;
    ++now;
    top_file.Poll();
    items_file.Poll();
    window_file.Poll();
    if (!window) icons.Poll(nullptr); // 索引の読み込みと、途中の作業の後始末だけ
    if (items_file.GetState() == SdFile::State::Ready) table_broken = !table.Load(items_file.Take());
    others = in.others;
    room_place::Step();
    const bool want = enabled && ResourceState() == Resources::Ready && module::EditorOpen();
    if (stage == Stage::Retiring) {
        if (++wait_frames < RetireFrames) return out;
        ReleaseAll();
        stage = Stage::Idle;
        wait_frames = 0;
    }
    if (stage == Stage::Idle) {
        if (!want) { wait_frames = 0; return out; }
        if (wait_frames) { --wait_frames; return out; }
        top.reset(new (std::nothrow) Top);
        if (!top || !top->Build()) {
            top.reset();
            wait_frames = RetryFrames;
            if (!build_failed) out.notice = Notice::Tabs;
            build_failed = true;
            return out;
        }
        build_failed = false;
        touch_before = in.touching; // 組んだ時に押していた指とボタンは使わない
        keys_before = in.buttons;
        top_touch = false;
        stage = Stage::Live;
    }
    StepLive(in, want, out);
    if (stage == Stage::Live) {
        out.block_all = state != State::Closed;
        out.block_x = !top->leaving;
        out.block_touch = top_touch;
    }
    return out;
}
bool CameraFocus() { return stage == Stage::Live && state != State::Closed && !others; }
bool Busy() { return decision.active || (stage == Stage::Live && state != State::Closed); }
void Shutdown() {
    enabled = false;
    // 描いている途中かもしれないので、登録だけ外して、ヒープへは返さない。
    if (auto *left = window.release()) left->Detach();
    if (auto *left = top.release()) left->layout.Detach();
    stage = Stage::Idle;
    state = State::Closed;
    editor_fade::Shutdown();
    wired = false;
}
} // namespace gohan::game::room_catalog
