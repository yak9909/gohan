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
core::Signal missing;         // 資源を読めなかった（Step が書き、Set が読む）
core::Signal asked;           // ON を頼まれた
bool ready = false, running = false, waiting = false;
core::AskGate gate;
block::Owner input_owner;
block::Mask others = 0; // ほかの画面が止めている区分。読めなかったフレームは前の値を使う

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
// 資源は、初めて ON を頼まれてから読む。読んでいる間も ON は受け付け、届いた所から出す。読めなければ OFF に戻す。
void StepResources() {
    using State = game::SdFile::State;
    auto &file = game::SharedTrashFile();
    if (gate.Step(asked.Take())) {
        waiting = true;
        file.Request(); // 前に失敗していても読み直す
        catalog::RequestResources();
    }
    file.Poll();
    if (!waiting) return;
    const auto lists = catalog::ResourceState();
    const bool failed = file.GetState() == State::Failed || lists == catalog::Resources::Failed;
    if (!failed && (file.GetState() != State::Ready || lists != catalog::Resources::Ready)) return;
    waiting = false;
    missing.Set(failed);
    if (!failed) return;
    wanted.Set(false);
    gate.Step(true); // 固定は次のフレームからまた頼んでくるが、新しい操作とは数えない
    menu::PostText(Title, "SDのgohan/commonに、hhd_で始まるファイルがそろっていません。", true);
}
void Step() {
    StepResources();
    if (const bool want = wanted.Get(); want != running) {
        catalog::Enable(want);
        trash::Enable(want);
        running = want;
    }
    const auto pad = ui::input::Read();
    block::Global().ReadOthers(input_owner, others);
    const bool busy = ui::native_panels::PanelInput().Blocked() || (others & block::part::Touch);
    const auto out = catalog::Step({pad.buttons, pad.touching, pad.x, pad.y, busy});
    if (const char *text = Text(out.notice)) menu::PostText(Title, text, true);
    const block::Mask some = (out.block_x ? block::part::X : 0) | (out.block_touch ? block::part::Touch : 0);
    block::Global().Set(input_owner, {out.block_all ? block::group::Everything : some, 0});
    // リストが開いている間も、メニューと同じくゴミ箱は使わせない。
    const bool trash_ready = game::SharedTrashFile().GetState() == game::SdFile::State::Ready;
    if (trash_ready && trash::Step({pad.touching, pad.x, pad.y, game::ReadInputSnapshot().touching, busy || out.block_all}))
        menu::PostText(Title, "ゴミ箱の資源を読み込めません。", true);
}
menu::Result Set(bool on) {
    if (!ready) return menu::Result::Unsupported;
    if (on) asked.Set();
    if (on && missing.Get()) return menu::Result::Failed; // 読み直しは Step が始める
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
