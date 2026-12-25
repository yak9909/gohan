#include "features/view_dev/view_dev.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "game/field_orbit.hpp"
#include "game/field_view.hpp"
#include "game/hook_batch.hpp"
#include "menu/game_result.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"
#include <cstdio>

namespace gohan::features::view_dev {
namespace {
namespace view = game::field_view;

namespace orbit = game::field_orbit;
namespace block = core::input_block;
namespace button = ui::input::button;
namespace pad = ui::input::pad;
bool told = false, turning = false, reset_held = false;
block::Owner owner;
block::Effective demand; // 読めなかったフレームは前の値を使う
std::uint32_t demand_generation = 0;

// カメラの操作。L を押している間はスライドパッドと十字、New 3DS では C スティックと ZL・ZR でも。
void StepOrbit() {
    // ほかの画面が L やスライドパッドを使っている間は、カメラを動かさない。自分の分は数えない。
    static block::Mask mine = 0;
    block::Global().Read(demand, demand_generation);
    const bool others = (demand.block & ~mine & (block::part::L | block::part::SlidePad)) != 0;
    const bool can = turning && !others && !ui::native_panels::PanelInput().Blocked();
    orbit::Input in;
    block::Mask wanted = 0;
    bool reset = false;
    if (can) {
        const auto now = ui::input::Read();
        const auto axis = [](std::uint8_t bits, std::uint8_t minus, std::uint8_t plus) { return float((bits & plus) != 0) - float((bits & minus) != 0); };
        wanted = block::part::L; // L は走るのにも使うので、カメラ用の間はゲームへ渡さない（B と R で走れる）
        in.turn = axis(now.stick, pad::Left, pad::Right);
        in.tilt = axis(now.stick, pad::Down, pad::Up);
        in.zoom = float((now.buttons & button::ZL) != 0) - float((now.buttons & button::ZR) != 0);
        if (now.buttons & button::L) {
            wanted |= block::part::SlidePad | block::group::DPad | block::part::R;
            if (now.pad) { in.turn = axis(now.pad, pad::Left, pad::Right); in.tilt = axis(now.pad, pad::Down, pad::Up); }
            if (now.buttons & (button::Up | button::Down)) in.zoom = float((now.buttons & button::Down) != 0) - float((now.buttons & button::Up) != 0);
            reset = (now.buttons & button::R) != 0;
        }
    }
    in.reset = reset && !reset_held;
    reset_held = reset;
    orbit::SetInput(in);
    if (wanted != mine) {
        block::Global().Set(owner, {wanted, 0});
        mine = wanted;
    }
}
void Step() {
    StepOrbit();
    view::Step();
    if (game::field_flat_live::Report r; view::TakeFlatReport(r)) {
        char text[160];
        std::snprintf(text, sizeof(text), "地面 %u（失敗 %u）・部品 %u・影 %u・そのまま %u・列 %u/%u%s", r.acres, r.failed, r.parts, r.shadows, r.left, r.used, r.capacity,
                      r.finished ? "" : "。途中で止まりました。建物に入って外へ出ると直ります");
        menu::PostText("地面と物を平らにする", text, !r.finished);
    }
    const bool crowded = view::Crowded();
    if (crowded && !told) menu::PostText("映る広さを変える", "ここは物が多いので、遠くの物を減らしています");
    told = crowded;
}
menu::Result SetOrbit(bool on) {
    if (owner.slot == 0xFF) return menu::Result::Unsupported;
    turning = on;
    orbit::Enable(on);
    return menu::Result::Ok;
}
bool Wire() {
    if (block::Global().Acquire("field orbit", owner) != block::Result::Ok) return false;
    const auto r = core::frame::Global().Add(Step, 48).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    // 使えない版では、その項目だけが「対応していない」になる
    view::Wire();
    orbit::Wire(); // 描く範囲と、平らな時のカメラの角にも使う
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    block::Global().Release(owner);
    game::PausedGame pause;
    orbit::Shutdown();
    view::Shutdown();
}
menu::Result SetFlat(bool on) {
    const auto result = menu::FromGame(view::SetFlat(on));
    if (result == menu::Result::Ok && view::FlatNeedsMove()) menu::PostText("地面と物を平らにする", "建物に入って、外へ出ると変わります");
    return result;
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevViewFlat, menu::Patch{.set = SetFlat, .is_active = view::FlatActive}),
    GOHAN_ITEM(menu::MenuId::DevViewOrbit, menu::Patch{.set = SetOrbit, .is_active = [] { return turning; }}),
    GOHAN_ITEM(menu::MenuId::DevViewWide, menu::Patch{.set = [](bool on) { return menu::FromGame(view::SetWide(on)); }, .is_active = view::WideActive}),
    GOHAN_ITEM(menu::MenuId::DevViewAngle, menu::SettingValue{.applied = [](menu::s32 v) { view::SetAngle(int(v)); }}),
};
const core::Feature feature{"view_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::view_dev
#endif
