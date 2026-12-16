#include "features/pocket_trash/pocket_trash.hpp"
#include "game/hhd_trash.hpp"
#include "game/hook_batch.hpp"
#include "game/pocket_trash.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"

namespace gohan::features::pocket_trash {
namespace {
namespace trash = game::pocket_trash;
namespace block = core::input_block;
namespace button = ui::input::button;
constexpr const char *Title = "手紙アイコン->ゴミ箱";
core::Signal wanted; // 項目の状態。起動時の保存の戻しはメインのスレッドから来る
core::Signal loaded, missing; // arc の読み込みの結果（Step が書き、Set が読む）
core::Signal asked;           // arc がまだ無い時に ON を頼まれた
bool ready = false, running = false;
// 固定・戻しは毎フレーム ON を頼む。間が空いた頼みだけを新しい操作とみなし、読み直しと通知は 1 回にする。
constexpr unsigned AskGap = 30;
unsigned quiet = AskGap;
bool tell = false;
block::Owner input_owner;
bool touch_capture = false, was_choosing = false;

void Step() {
    using State = game::TrashFile::State;
    auto &file = game::SharedTrashFile();
    if (file.GetState() == State::Idle) file.Request();
    if (asked.Take()) {
        if (quiet >= AskGap) {
            tell = true;
            file.Request(); // 前に失敗していても読み直す
        }
        quiet = 0;
    } else if (quiet < AskGap) ++quiet;
    file.Poll();
    loaded.Set(file.GetState() == State::Ready);
    missing.Set(file.GetState() == State::Failed);
    if (tell && file.GetState() != State::Loading) {
        tell = false;
        if (missing.Get()) menu::PostText(Title, "common/hhd_decorate.arcを読み込めません。", true);
    }
    if (const bool want = wanted.Get(); want != running) {
        trash::Enable(want);
        running = want;
    }
    const bool menu_visible = ui::native_panels::PanelInput().Blocked();
    const auto pad = ui::input::Read();
    const auto down = [&pad](std::uint16_t bit) { return (pad.buttons & bit) != 0; };
    const auto out = trash::Step({menu_visible,
                                  {down(button::A), down(button::B), down(button::Up), down(button::Down), down(button::Left),
                                   down(button::Right)},
                                  pad.touching, pad.x, pad.y});
    if (out.build_failed)
        menu::PostText(Title, "ゴミ箱の資源を読み込めません。", true);
    // 確認の間はゲームの入力を全部止める。開いた時の指は、離すまでゲームへ渡さない。
    if (out.choosing && !was_choosing) touch_capture = true;
    was_choosing = out.choosing;
    if (!pad.touching) touch_capture = false;
    block::Global().Set(input_owner, {out.choosing ? block::group::Everything : touch_capture ? block::part::Touch : 0, 0});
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

bool Wire() {
    if (trash::Wire() != game::Result::Ok) return false;
    if (block::Global().Acquire("pocket trash", input_owner) != block::Result::Ok) {
        game::PausedGame pause;
        trash::Shutdown();
        return false;
    }
    const auto change = core::frame::Global().Add(Step, 58);
    if (change.result != core::frame::Result::Queued && change.result != core::frame::Result::Unchanged) {
        game::PausedGame pause;
        trash::Shutdown();
        block::Global().Release(input_owner);
        return false;
    }
    ready = true;
    return true;
}
void Shutdown() {
    game::PausedGame pause;
    ready = running = false;
    core::frame::Global().Remove(Step);
    trash::Shutdown();
    block::Global().Release(input_owner);
}
const core::Feature feature{"pocket_trash", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::ItemsPocketTrash, menu::Patch{.set = Set, .is_active = Active})};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::pocket_trash
