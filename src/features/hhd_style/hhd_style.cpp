#include "features/hhd_style/hhd_style.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "features/hhd_style/clone_tuning.hpp"
#include "features/hhd_style/doll.hpp"
#include "features/hhd_style/rules.hpp"
#include "game/game_sound.hpp"
#include "game/hook_batch.hpp"
#include "game/input_hook.hpp"
#include "game/look_sync.hpp"
#include "game/player_face.hpp"
#include "game/player_look.hpp"
#include "game/style_sound.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"

namespace gohan::features::hhd_style {
namespace {
namespace style = game::style;
namespace sound = game::sound;
namespace block = core::input_block;
namespace button = ui::input::button;
constexpr const char *Title = "HHD式スタイル変更";
constexpr unsigned WaitLimit = 180; // 下画面が空くのを待つ上限（6 秒）
using namespace game::style_sound;

block::Owner input_owner;
bool wired = false, open = false, opened_sound = false, clone_ready = false;
unsigned wait = 0;
style::View view;
HairPager pager;
Doll doll;
ui::native_panels::InputGate gate;
std::uint16_t previous = 0;
bool touching = false;
Target pressed; // 触れている的

ui::StylePanel &Panel() { return ui::native_panels::Style(); }
style::Screen &Screen() { return Panel().Content(); }

void Decide(Target target) {
    const bool page = target.kind == Target::PreviousPage || target.kind == Target::NextPage;
    if (!page) Screen().Decide(target); // ページ送りには押した形が無い。流れている動きを打ち切らない
    switch (target.kind) {
    case Target::None: case Target::Decide: return;
    case Target::Mode:
        sound::Play(view.hair_mode ? SoundToFace : SoundToHair);
        sound::Play(SoundMode);
        view.hair_mode = !view.hair_mode;
        return;
    case Target::PreviousPage: case Target::NextPage:
        sound::Play(target.kind == Target::NextPage ? SoundNext : SoundPrevious);
        return pager.RequestStep(target.kind == Target::NextPage ? 1 : -1, ui::input::NowMs());
    case Target::EyeShape: sound::Play(SoundPick); view.choice.eye_shape = target.index; return;
    case Target::Hair: sound::Play(SoundPick); view.choice.hair = target.index; return;
    case Target::EyeColor: sound::Play(SoundColor); view.choice.eye_color = target.index; return;
    case Target::Skin: sound::Play(SoundColor); view.choice.skin = target.index; return;
    case Target::HairColor: sound::Play(SoundColor); view.choice.hair_color = target.index; return;
    }
}
// 触れた的の上で離したら決める。外れたら取り消す。離して決めた的を返す。
Target StepTouch(const ui::input::Snapshot &pad, std::uint32_t now) {
    Target decided;
    if (pad.touching && !touching) {
        pressed = view.hair_mode && tables::PageArea.Has(pad.x, pad.y) ? pager.Press(pad.x, pad.y, now) : Hit(pad.x, pad.y, view.hair_mode);
        if (pressed.kind && pressed.kind != Target::PreviousPage && pressed.kind != Target::NextPage) sound::Play(SoundTouch);
    } else if (pad.touching) {
        const bool on = pager.Touching() ? pager.Hold(pad.x, pad.y, now, pressed) : Hit(pad.x, pad.y, view.hair_mode) == pressed;
        if (!on) pressed = {};
    } else if (touching) {
        if (pager.Touching()) pager.Release(now);
        decided = pressed;
        pressed = {};
    }
    touching = pad.touching;
    return decided;
}
void CancelTouch(std::uint32_t now) {
    if (pager.Touching()) pager.Release(now);
    pressed = {};
    touching = false;
}
void Publish() {
    view.page = pager.Page();
    view.offset = pager.Offset();
    view.pressed = pressed;
    Screen().Set(view);
}

menu::Result Open() {
    if (!wired || ui::bottom_screen_lease::Status().stopping) return menu::Result::Unsupported;
    if (!Panel().Drained()) return menu::Result::Busy; // 前の画面を片付けている
    view = {};
    if (!style::ReadLook(view.choice, view.girl)) return menu::Result::NotReady;
    pager.Reset(view.choice.hair >= 0 ? view.choice.hair / int(tables::HairCells) : view.girl ? HairPages / 2 : 0); // 自分の性別の髪から
    gate.Filter(ui::input::Read(), true); // 開いた時に押していたボタンとタッチは、離すまで使わない
    previous = 0;
    touching = opened_sound = false;
    pressed = {};
    wait = 0;
    Panel().Open();
#ifdef GOHAN_DEV
    clone_tuning::Yield();
#endif
    doll.Open(view.choice);
    open = true;
    Publish();
    if (!clone_ready) menu::PostText(Title, "プレイヤーのモデルを出せません。", true);
    return menu::Result::Ok;
}
void Close() {
    open = false;
    pressed = {}; // 触れたまま閉じても、沈んだ形で退場させない
    Publish();
    doll.Close();
    Panel().Close();
}
const char *Text(style::Screen::Failure failure) {
    switch (failure) {
    case style::Screen::Failure::File: return "SDのgohan/commonにhhd_charcreate.arcがありません。";
    case style::Screen::Failure::Memory: return "ゲームのメモリの空きが足りません。";
    case style::Screen::Failure::Layout: return "画面を組み立てられません。";
    case style::Screen::Failure::None: break;
    }
    return nullptr;
}
bool StepOpen() {
    const bool blocked = ui::native_panels::PanelInput().Blocked(); // メニューを開いている間は触れない
    const auto pad = gate.Filter(ui::input::Read(), blocked);
    const auto now = ui::input::NowMs();
    const std::uint16_t down = pad.buttons & ~previous;
    previous = pad.buttons;
    if (const char *text = Text(Screen().Error())) {
        menu::PostText(Title, text, true);
        return false;
    }
    if (Panel().Waiting() && ++wait > WaitLimit) {
        menu::PostText(Title, "下画面を切り替えられませんでした。", true);
        return false;
    }
    if (Screen().Shown() && !opened_sound) {
        sound::Play(SoundOpen);
        opened_sound = true;
    }
    if (down & button::B) {
        if (opened_sound) sound::Play(SoundCancel);
        return false;
    }
    if (!Screen().Live() || blocked) CancelTouch(now); // 出てくるまで受け付けない
    else {
        if (down & button::Y) sound::Play(doll.ToggleHead() ? SoundHeadOff : SoundHeadOn);
        doll.Turn(game::ReadInputSnapshot().slide_x, now);
        if (view.hair_mode && (down & (button::L | button::R))) Decide({down & button::L ? Target::PreviousPage : Target::NextPage});
        if (const auto target = StepTouch(pad, now); target.kind) {
            Decide(target);
            if (target.kind == Target::Decide) {
                sound::Play(SoundDecide);
                pressed = {};
                Publish();
                if (!style::ApplyLook(view.choice)) menu::PostText(Title, "プレイヤーが見つからず反映できませんでした。", true);
                return false;
            }
        }
    }
    // 髪のページが動くのは、髪の画面で操作を受けている間だけ。
    if (!Screen().Live() || blocked || !view.hair_mode) pager.Pause(now);
    else if (!pager.Touching()) pager.Idle(now);
    Publish();
    doll.Step(view.choice, Screen().Live());
    return true;
}
bool Step() { // false を返すと、メニューは閉じた扱いにする（close は呼ばれない）
    if (StepOpen()) return true;
    Close();
    return false;
}
// 毎フレーム。退場して片付くまで、ゲームの入力を全部止めておく。複製と顔の読み直しは、閉じた後も借りた物を返し終えるまで進める。
void StepFrame() {
    game::player_clone::Step();
#ifdef GOHAN_DEV
    clone_tuning::Step();
#endif
    game::player_face::Step();
    game::look_sync::Step();
    block::Global().Set(input_owner, {open || !Panel().Drained() ? block::group::Everything : 0, 0});
}

bool Wire() {
    if (wired) return true;
    if (block::Global().Acquire("hhd style", input_owner) != block::Result::Ok) return false;
    const auto result = core::frame::Global().Add(StepFrame, 56).result;
    wired = result == core::frame::Result::Queued || result == core::frame::Result::Unchanged;
    if (!wired) block::Global().Release(input_owner);
    else clone_ready = game::player_clone::Wire() == game::Result::Ok; // 使えなくても画面は開ける。開いた時に知らせる
    return wired;
}
void Shutdown() {
    if (!wired) return;
    if (open) Panel().Close(); // 複製は下でまとめて止める。パネルの排他は、ゲームを止める前に取る
    open = false;
    core::frame::Global().Remove(StepFrame);
    {
        game::PausedGame pause;
        game::player_clone::Shutdown();
    }
    block::Global().Release(input_owner);
    wired = false;
}
const core::Feature feature{"hhd_style", Wire, Shutdown, core::ShutdownStage::Other};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::PlayerStyleHhd, menu::Mode{.open = Open, .step = Step, .close = Close})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::hhd_style
