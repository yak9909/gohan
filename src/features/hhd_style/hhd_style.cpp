#include "features/hhd_style/hhd_style.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "features/hhd_style/rules.hpp"
#include "game/game_sound.hpp"
#include "game/player_look.hpp"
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
constexpr std::uint32_t SoundOpen = 0x010003C2, SoundTouch = 0x01000398, SoundPick = 0x01000413, SoundColor = 0x01000449;
constexpr std::uint32_t SoundToHair = 0x01000417, SoundToFace = 0x01000412, SoundMode = 0x010004E1; // SoundMode は両方で重ねる
constexpr std::uint32_t SoundDecide = 0x0100038F, SoundCancel = 0x01000391, SoundNext = 0x0100039C, SoundPrevious = 0x0100039D;

block::Owner input_owner;
bool wired = false, open = false, opened_sound = false;
unsigned wait = 0;
style::View view;
HairPager pager;
ui::native_panels::InputGate gate;
std::uint16_t previous = 0;
bool touching = false;
Target pressed; // 触れている的

ui::StylePanel &Panel() { return ui::native_panels::Style(); }
style::Screen &Screen() { return Panel().Content(); }

void Decide(Target target) {
    Screen().Decide(target);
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
    open = true;
    Publish();
    return menu::Result::Ok;
}
void Close() {
    open = false;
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
    if (!pager.Touching()) pager.Idle(now);
    Publish();
    return true;
}
bool Step() { // false を返すと、メニューは閉じた扱いにする（close は呼ばれない）
    if (StepOpen()) return true;
    Close();
    return false;
}
// 退場して片付くまで、ゲームの入力を全部止めておく。
void StepBlock() {
    block::Global().Set(input_owner, {open || !Panel().Drained() ? block::group::Everything : 0, 0});
}

bool Wire() {
    if (wired) return true;
    if (block::Global().Acquire("hhd style", input_owner) != block::Result::Ok) return false;
    const auto result = core::frame::Global().Add(StepBlock, 56).result;
    wired = result == core::frame::Result::Queued || result == core::frame::Result::Unchanged;
    if (!wired) block::Global().Release(input_owner);
    return wired;
}
void Shutdown() {
    if (!wired) return;
    if (open) Close();
    core::frame::Global().Remove(StepBlock);
    block::Global().Release(input_owner);
    wired = false;
}
const core::Feature feature{"hhd_style", Wire, Shutdown, core::ShutdownStage::Other};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::PlayerStyleHhd, menu::Mode{.open = Open, .step = Step, .close = Close})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::hhd_style
