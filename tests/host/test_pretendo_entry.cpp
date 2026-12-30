// 「Pretendoに接続」を、メニューの項目から確かめる。初めから ON で、触らなくてもつなぐ先が替わる。ゲームの側は代役。
#include "features/pretendo/pretendo.hpp"
#include "core/frame.hpp"
#include "game/hook_batch.hpp"
#include "game/pretendo.hpp"
#include "game/pretendo_rules.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan;
namespace {
bool ready = true, connected = false, keep_fails = false;
unsigned fixes = 0, sets = 0, blocked = 0;
const menu::Bound &Binding(menu::MenuId id) {
    for (const auto &b : features::pretendo::Bindings())
        if (b.item == static_cast<menu::u16>(id)) return b;
    assert(false);
    return features::pretendo::Bindings().front();
}
void Apply(menu::MenuId id, bool on) { Binding(id).setting.applied(on); }
} // namespace
namespace gohan::game {
const HookBackend &NativeHookBackend() {
    static const HookBackend backend{[] { return true; }, [] { return false; }, [](bool) {}, nullptr, nullptr, nullptr};
    return backend;
}
} // namespace gohan::game
namespace gohan::game::pretendo {
void Wire() {}
void Shutdown() { connected = false; }
Result Set(bool on) {
    if (!ready) return Result::Unsupported;
    ++sets;
    connected = on;
    return Result::Ok;
}
bool IsOn() { return connected; }
Result Keep(unsigned wanted) { fixes = wanted; return !ready ? Result::Unsupported : keep_fails ? Result::Failed : Result::Ok; }
unsigned TakeBlocked() { const unsigned taken = blocked; blocked = 0; return taken; }
} // namespace gohan::game::pretendo

int main() {
    using Id = menu::MenuId;
    const auto &item = menu::kMenuItems[static_cast<menu::u16>(Id::GamePretendoConnect)];
    assert(item.def == 1 && item.persist && item.behavior == menu::Behavior::Value);
    const auto &feature = features::pretendo::Feature();
    menu::Notice notice;

    // 何も触らない: 最初のフレームでつなぐ先が替わり、直しも全部効く。毎フレームは書き直さない。
    assert(feature.Wire() && !connected);
    core::frame::Dispatch();
    assert(connected && fixes == game::pretendo::AllFixes && sets == 1 && !menu::TakeNotice(notice));
    core::frame::Dispatch();
    assert(sets == 1);
    // 守りはどれも項目で切れて、防いだ時は 1 回だけ知らせる。
    struct Guard { Id id; unsigned fix; };
    const Guard guards[] = {{Id::GamePretendoGuard, game::pretendo::PostGuard}, {Id::GamePretendoTownGuard, game::pretendo::TownGuard},
                            {Id::GamePretendoDesignGuard, game::pretendo::DesignGuard},
                            {Id::GamePretendoIslandDisplay, game::pretendo::IslandDisplay}};
    for (const auto &guard : guards) {
        assert(menu::kMenuItems[static_cast<menu::u16>(guard.id)].def == 1);
        Apply(guard.id, false);
        core::frame::Dispatch();
        assert(connected && fixes == (game::pretendo::AllFixes & ~guard.fix));
        Apply(guard.id, true);
        blocked = guard.fix;
        core::frame::Dispatch();
        assert(fixes == game::pretendo::AllFixes && menu::TakeNotice(notice) && notice.red);
        core::frame::Dispatch();
        assert(!menu::TakeNotice(notice));
    }
    // 同時に防いだ時も、全部を順に知らせる。
    blocked = game::pretendo::PostGuard | game::pretendo::TownGuard | game::pretendo::DesignGuard | game::pretendo::IslandDisplay;
    for (unsigned i = 0; i < 4; ++i) {
        core::frame::Dispatch();
        assert(menu::TakeNotice(notice));
    }
    core::frame::Dispatch();
    assert(!menu::TakeNotice(notice));
    // OFF にして、もう一度 ON。
    Apply(Id::GamePretendoConnect, false);
    core::frame::Dispatch();
    assert(!connected);
    // 直しだけを替えても、接続の選択は変わらない。
    Apply(Id::GamePretendoIsland, false);
    core::frame::Dispatch();
    assert(!connected && fixes == (game::pretendo::AllFixes & ~game::pretendo::IslandRoom));
    Apply(Id::GamePretendoConnect, true);
    core::frame::Dispatch();
    assert(connected && fixes == (game::pretendo::AllFixes & ~game::pretendo::IslandRoom));
    // 直しを入れられない時も、OFF は効く。ON にはしない。
    keep_fails = true;
    Apply(Id::GamePretendoConnect, false);
    core::frame::Dispatch();
    assert(!connected && menu::TakeNotice(notice) && notice.red);
    Apply(Id::GamePretendoConnect, true);
    core::frame::Dispatch();
    assert(!connected && menu::TakeNotice(notice) && notice.red);
    keep_fails = false;
    // 使えない版では、つながらない事を 1 回だけ知らせる。
    ready = false;
    Apply(Id::GamePretendoConnect, true);
    core::frame::Dispatch();
    assert(menu::TakeNotice(notice) && notice.red);
    core::frame::Dispatch();
    assert(!menu::TakeNotice(notice));
    ready = true;
    feature.Shutdown();
    core::frame::Dispatch();
    assert(!connected);

    // 固定した OFF が最初のフレームより前に戻った時は、OFF のまま始まる。
    assert(feature.Wire());
    Apply(Id::GamePretendoConnect, false);
    core::frame::Dispatch();
    assert(!connected);
    feature.Shutdown();
    std::puts("pretendo entry: ok");
}
