#include "features/best_friend/best_friend.hpp"
#include "core/frame.hpp"
#include "game/best_friend.hpp"
#include "game/shizue_skip.hpp"
#include "menu/game_result.hpp"
#include "menu_ids.hpp"

namespace gohan::features::best_friend {
namespace {
namespace native = game::best_friend;
bool Wire() {
    if (!native::Wire()) return true; // 対応しない版ではこの項目だけ利用不可。
    const auto result = core::frame::Global().Add(native::Step,125).result;
    if (result != core::frame::Result::Queued && result != core::frame::Result::Unchanged) {
        native::Shutdown(); return false;
    }
    game::shizue_skip::SetExitObserver(native::MarkStartup);
    return true;
}
void Shutdown() {
    game::shizue_skip::SetExitObserver(nullptr);
    native::Shutdown();
    for (unsigned i=0;i<32;++i) {
        const auto result=core::frame::Global().Remove(native::Step).result;
        if (result==core::frame::Result::Queued || result==core::frame::Result::Unchanged) break;
    }
}
menu::Result Set(bool on) { return menu::FromGame(native::Set(on)); }
const core::Feature feature{"best_friend", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[]{GOHAN_ITEM(menu::MenuId::GameBestFriend,menu::Patch{.set=Set,.is_active=native::IsActive})};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
void StopForExit() { native::StopForExit(); }
} // namespace gohan::features::best_friend
