#include "features/room_decorate/room_decorate.hpp"
#include "core/ask_gate.hpp"
#include "core/frame.hpp"
#include "core/signal.hpp"
#include "game/hhd_trash.hpp"
#include "game/hook_batch.hpp"
#include "game/input_hook.hpp"
#include "game/room_trash.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"

namespace gohan::features::room_decorate {
namespace {
namespace trash = game::room_trash;
constexpr const char *Title = "模様替えにゴミ箱";
core::Signal wanted;          // 項目の状態。起動時の保存の戻しはメインのスレッドから来る
core::Signal loaded, missing; // 資源の読み込みの結果（Step が書き、Set が読む）
core::Signal asked;           // 資源がまだ無い時に ON を頼まれた
bool ready = false, running = false, tell = false;
core::AskGate gate;

void Step() {
    using State = game::TrashFile::State;
    auto &file = game::SharedTrashFile();
    if (file.GetState() == State::Idle) file.Request();
    if (gate.Step(asked.Take())) {
        tell = true;
        file.Request(); // 前に失敗していても読み直す
    }
    file.Poll();
    loaded.Set(file.GetState() == State::Ready);
    missing.Set(file.GetState() == State::Failed);
    if (tell && file.GetState() != State::Loading) {
        tell = false;
        if (missing.Get()) menu::PostText(Title, "SDのgohan/common/hhd_decorate.arcを読めません。", true);
    }
    if (const bool want = wanted.Get(); want != running) {
        trash::Enable(want);
        running = want;
    }
    const auto pad = ui::input::Read();
    if (trash::Step({pad.touching, pad.x, pad.y, game::ReadInputSnapshot().touching,
                     ui::native_panels::PanelInput().Blocked()}))
        menu::PostText(Title, "ゴミ箱の資源を読み込めません。", true);
}
[[maybe_unused]] menu::Result Set(bool on) {
    if (!ready) return menu::Result::Unsupported;
    if (on && !loaded.Get()) {
        asked.Set();
        return missing.Get() ? menu::Result::Failed : menu::Result::NotReady;
    }
    wanted.Set(on);
    return menu::Result::Ok;
}
[[maybe_unused]] bool Active() { return wanted.Get(); }
void Stop() {
    game::PausedGame pause;
    trash::Shutdown();
}
bool Wire() {
    if (trash::Wire() != game::Result::Ok) return false;
    const auto result = core::frame::Global().Add(Step, 58).result;
    if (result != core::frame::Result::Queued && result != core::frame::Result::Unchanged) { Stop(); return false; }
    ready = true;
    return true;
}
void Shutdown() {
    ready = running = false;
    core::frame::Global().Remove(Step);
    Stop();
}
const core::Feature feature{"room_decorate", Wire, Shutdown, core::ShutdownStage::GameHooks};
#ifdef GOHAN_DEV
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::GameIndoorCatalog, menu::Patch{.set = Set, .is_active = Active})};
#endif
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() {
#ifdef GOHAN_DEV
    return bindings;
#else
    return {};
#endif
}
} // namespace gohan::features::room_decorate
