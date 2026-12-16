#include "features/room_camera/room_camera.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "game/hook_batch.hpp"
#include "game/input_filter.hpp"
#include "game/room_camera.hpp"
#include "game/room_catalog.hpp"
#include "game/room_copy.hpp"
#include "game/room_interior.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"

namespace gohan::features::room_camera {
namespace {
namespace camera = game::room_camera;
namespace block = core::input_block;
core::Signal wanted; // 項目の状態。起動時の保存の戻しはメインのスレッドから来る
bool ready = false;
block::Effective demand; // 読めなかったフレームは前の値を使う
std::uint32_t demand_generation = 0;

void Step() {
    camera::Enable(wanted.Get());
    block::Global().Read(demand, demand_generation);
    // 家具リストはゲームの入力を全部止めるが、その間もカメラは動かせる。
    const bool list = game::room_catalog::CameraFocus();
    const std::uint32_t keys = list ? game::input_filter::HeldBits(ui::input::Read().buttons & block::group::DPad) : 0;
    // 内装を替えている間と、複製の窓が出ている間は動かさない。
    const bool stop = ui::native_panels::PanelInput().Blocked() || game::room_interior::Busy() || game::room_copy::Choosing();
    camera::SetGate({stop, list, keys, !list && (demand.block & block::part::SlidePad) != 0});
}
menu::Result Set(bool on) {
    if (!ready) return menu::Result::Unsupported;
    wanted.Set(on);
    return menu::Result::Ok;
}
bool Active() { return wanted.Get(); }
void Stop() {
    game::PausedGame pause;
    camera::Shutdown();
}
bool Wire() {
    if (camera::Wire() != game::Result::Ok) return false;
    const auto result = core::frame::Global().Add(Step, 58).result;
    if (result != core::frame::Result::Queued && result != core::frame::Result::Unchanged) { Stop(); return false; }
    ready = true;
    return true;
}
void Shutdown() {
    ready = false;
    core::frame::Global().Remove(Step);
    Stop();
}
const core::Feature feature{"room_camera", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::GameIndoorCamera, menu::Patch{.set = Set, .is_active = Active})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::room_camera
