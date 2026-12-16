#include "features/room_decorate/room_decorate.hpp"
#include "core/ask_gate.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "game/hhd_trash.hpp"
#include "game/hook_batch.hpp"
#include "game/input_hook.hpp"
#include "game/room_catalog.hpp"
#include "game/room_trash.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"

namespace gohan::features::room_decorate {
namespace {
namespace catalog = game::room_catalog;
namespace trash = game::room_trash;
namespace block = core::input_block;
constexpr const char *Title = "模様替えに家具リスト";
core::Signal wanted;          // 項目の状態。起動時の保存の戻しはメインのスレッドから来る
core::Signal loaded, missing; // 資源の読み込みの結果（Step が書き、Set が読む）
core::Signal asked;           // 資源がまだ無い時に ON を頼まれた
bool ready = false, running = false, tell = false, requested = false;
core::AskGate gate;
block::Owner input_owner;

const char *Text(catalog::Notice notice) {
    switch (notice) {
    case catalog::Notice::Tabs: return "リストのタブを組み立てられません。";
    case catalog::Notice::File: return "SDのgohan/commonにある、リストのarcを読めません。";
    case catalog::Notice::Layout: return "リストの窓を組み立てられません。";
    case catalog::Notice::Memory: return "ゲームのメモリの空きが足りず、リストを開けません。";
    case catalog::Notice::None: break;
    }
    return nullptr;
}
// 資源は、初めて ON を頼まれてから読む。
void StepResources() {
    using State = game::SdFile::State;
    auto &file = game::SharedTrashFile();
    if (gate.Step(asked.Take())) {
        tell = requested = true;
        file.Request(); // 前に失敗していても読み直す
        catalog::RequestResources();
    }
    file.Poll();
    if (!requested) return;
    const auto lists = catalog::ResourceState();
    const bool failed = file.GetState() == State::Failed || lists == catalog::Resources::Failed;
    loaded.Set(file.GetState() == State::Ready && lists == catalog::Resources::Ready);
    missing.Set(failed);
    if (tell && (failed || loaded.Get())) {
        tell = false;
        if (failed) menu::PostText(Title, "SDのgohan/commonに、hhd_で始まるファイルがそろっていません。", true);
    }
}
void Step() {
    StepResources();
    if (const bool want = wanted.Get(); want != running) {
        catalog::Enable(want);
        trash::Enable(want);
        running = want;
    }
    const auto pad = ui::input::Read();
    const bool menu_visible = ui::native_panels::PanelInput().Blocked();
    const auto out = catalog::Step({pad.buttons, pad.touching, pad.x, pad.y, menu_visible});
    if (const char *text = Text(out.notice)) menu::PostText(Title, text, true);
    block::Global().Set(input_owner, {out.block_all ? block::group::Everything : out.block_touch ? block::part::Touch : 0, 0});
    // リストが開いている間も、メニューと同じくゴミ箱は使わせない。
    if (trash::Step({pad.touching, pad.x, pad.y, game::ReadInputSnapshot().touching, menu_visible || out.block_all}))
        menu::PostText(Title, "ゴミ箱の資源を読み込めません。", true);
}
menu::Result Set(bool on) {
    if (!ready) return menu::Result::Unsupported;
    if (on && !loaded.Get()) {
        asked.Set();
        return missing.Get() ? menu::Result::Failed : menu::Result::NotReady;
    }
    wanted.Set(on);
    return menu::Result::Ok;
}
bool Active() { return wanted.Get(); }
void Stop() {
    game::PausedGame pause;
    trash::Shutdown();
    catalog::Shutdown();
}
bool Wire() {
    if (trash::Wire() != game::Result::Ok || catalog::Wire() != game::Result::Ok ||
        block::Global().Acquire("room decorate", input_owner) != block::Result::Ok) {
        Stop();
        return false;
    }
    // 室内カメラ（58）が、リストの開閉を同じフレームで見られるように先に動く。
    const auto result = core::frame::Global().Add(Step, 57).result;
    if (result != core::frame::Result::Queued && result != core::frame::Result::Unchanged) {
        Stop();
        block::Global().Release(input_owner);
        return false;
    }
    ready = true;
    return true;
}
void Shutdown() {
    ready = running = false;
    core::frame::Global().Remove(Step);
    Stop();
    block::Global().Release(input_owner);
}
const core::Feature feature{"room_decorate", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::GameIndoorCatalog, menu::Patch{.set = Set, .is_active = Active})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::room_decorate
