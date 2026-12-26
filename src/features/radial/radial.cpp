#include "features/radial/radial.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "features/radial/rules.hpp"
#include "game/game_sound.hpp"
#include "game/input_hook.hpp"
#include "game/radial_board.hpp"
#include "menu/notice.hpp"
#include "menu/open_request.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include <iterator>

namespace gohan::features::radial {
namespace {
namespace block = core::input_block;
namespace board = game::radial_board;
namespace button = ui::input::button;
namespace sound = game::sound;
constexpr const char *Title = "ラジアルメニュー";
constexpr menu::MenuId Items[] = {menu::MenuId::TownWorksEditor, menu::MenuId::ItemsMapEditor, menu::MenuId::DevTerrainEditor, menu::MenuId::DevGrassEditor}; // 絵の並びと同じ
constexpr block::Mask Borrowed = block::part::SlidePad | block::part::A | block::part::B;
Session session;
block::Owner input_owner;
bool wired = false, live = false, leaving = false;

void Hide() { live = false; }
menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    // エディターなどがスライドパッドかタッチを使っている間は出さない。知らせも出さない（L と R を使う画面で、同時に押しただけの時）。
    block::Mask others = 0;
    if (!block::Global().ReadOthers(input_owner, others) || (others & (block::part::SlidePad | block::part::Touch))) return menu::Result::Told;
    const auto held = ui::input::Read().buttons;
    session.Begin(ui::native_panels::PanelInput().Blocked() ? 0 : Trigger(held, button::A | button::B | button::X | button::Y), held);
    live = true;
    leaving = false;
    sound::Play(sound::TabOpen);
    return menu::Result::Ok;
}
void Close() {
    Hide();
    leaving = false;
    if (wired) block::Global().Set(input_owner, {0, 0});
}
bool Step() {
    const auto pad = ui::input::Read();
    if (leaving) { // 閉じるのに押した A と B は、離すまでゲームへ渡さない
        if (pad.buttons & (button::A | button::B)) return true;
        Close();
        return false;
    }
    block::Global().Set(input_owner, {Borrowed, 0});
    if (board::Now() == board::State::Failed) {
        menu::PostText(Title, "出すメモリが足りません。部屋を移ってから、もう一度出してください", true);
        Close();
        return false;
    }
    if (ui::native_panels::PanelInput().Blocked()) { session.Pause(pad.buttons); return true; }
    const auto slide = game::ReadInputSnapshot();
    switch (session.Step({slide.slide_x, slide.slide_y, pad.buttons}, int(std::size(Items)), button::A, button::B)) {
    case Event::None: return true;
    case Event::Moved: sound::Play(sound::CarryStep); return true;
    case Event::Decided:
        sound::Play(sound::Decide);
        menu::PostOpen(Items[session.Selected()]);
        break;
    case Event::Closed: sound::Play(sound::Cancel); break;
    }
    Hide();
    leaving = true;
    block::Global().Set(input_owner, {block::part::A | block::part::B, 0});
    return true;
}
void Draw() { board::Step(live, {session.Selected(), session.Cursor().x, session.Cursor().y}); }
bool Wire() {
    if (block::Global().Acquire("radial menu", input_owner) != block::Result::Ok) return true;
    const auto added = core::frame::Global().Add(Draw, 60).result; // メニューの処理の後
    wired = added == core::frame::Result::Queued || added == core::frame::Result::Unchanged;
    return true;
}
void Shutdown() {
    Close();
    core::frame::Global().Remove(Draw);
    board::Shutdown();
    if (wired) block::Global().Release(input_owner);
    wired = false;
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::DevRadial, menu::Mode{.open = Open, .step = Step, .close = Close})};
const core::Feature feature{"radial", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::radial
#endif
