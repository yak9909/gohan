// 公開要求・フレーム接続・終了待ちを、ゲームの更新の代役で通す。
#include "ui/lease/bottom_screen_lease.hpp"
#include "core/frame.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan;
namespace {
game::BottomScreenSnapshot image;
unsigned hides = 0, restores = 0, reads = 0, waits = 0, after_restore = 0;
bool finish_restore = false;
bool native_retired = false;
unsigned native_cleanups = 0;
void Tick() { core::frame::Dispatch(); }
}
namespace gohan::game {
BottomScreenSnapshot ReadBottomScreen() { ++reads; return image; }
void HideBottomScreen() { ++hides; }
void RestoreBottomScreen() {
    ++restores; image.tab_settled = false; image.map_enter_done = false;
}
void CloseBottomMenu() { assert(false); }
void CloseBottomChat() { assert(false); }
bool WireFieldReturnHold() { return true; }
void ShutdownFieldReturnHold() {}
void HoldFieldReturn(bool) {}
void ResumeFieldReturn() { assert(false); }
void SettleParkedField() { assert(false); }
void CloseBottomKeyboard() { assert(false); }
void RequestBottomScreenClose() { assert(false); }
void ClearBottomScreenClose() { assert(false); }
void BottomScreenWait(unsigned) {
    ++waits;
    if (restores && ++after_restore >= 4 && finish_restore) {
        image.tab_settled = image.tabs_present = image.map_present = image.map_enter_done = true;
    }
    Tick();
}
}
int main() {
    namespace lease = ui::bottom_screen_lease;
    image.field_ready = image.available = image.tab_settled = image.commands_consumed = image.tab_command_consumed = true;
    image.map_present = image.tabs_present = image.map_enter_done = true;
    assert(lease::Wire());
    // 排他取得は要求が反映されて復帰済みの場合だけ。未反映の古い状態で取得しない。
    constexpr std::uint32_t exclusive = 1u << 11;
    assert(!lease::AcquireExclusive(0) && !lease::AcquireExclusive(3));
    assert(lease::Acquire(1) && !lease::AcquireExclusive(exclusive));
    assert(lease::Release(1) && lease::ResourcesReturned(1));
    assert(!lease::AcquireExclusive(exclusive));
    Tick();
    assert(lease::AcquireExclusive(exclusive));
    assert(!lease::Acquire(1) && !lease::Acquire(exclusive, true) && !lease::AcquireExclusive(2) && !lease::HandOver(1));
    Tick(); assert(hides == 1);
    image.map_present = image.tabs_present = false;
    Tick(); Tick(); assert(lease::Status().hidden);
    assert(lease::Release(exclusive) && !lease::Acquire(1)); // 画面が参照する資源はまだ返していない
    Tick(); assert(restores == 0 && !lease::AcquireExclusive(2));
    assert(lease::ResourcesReturned(exclusive));
    assert(!lease::AcquireExclusive(2));
    Tick(); assert(restores == 1);
    assert(!lease::AcquireExclusive(2)); // 復帰中
    image.tab_settled = image.tabs_present = image.map_present = image.map_enter_done = true;
    Tick(); Tick(); assert(lease::Status().drained && lease::Status().restored);
    assert(lease::AcquireExclusive(exclusive));
    assert(lease::ResourcesReturned(exclusive) && !lease::Acquire(1)); // 資源が先でも所有中を守る
    assert(lease::Release(exclusive));
    Tick(); assert(lease::AcquireExclusive(exclusive));
    assert(!lease::ReleaseExclusive(2) && !lease::Acquire(1));
    assert(lease::ReleaseExclusive(exclusive) && lease::ReleaseExclusive(exclusive));
    assert(!lease::AcquireExclusive(2));
    Tick(); assert(lease::Acquire(1) && lease::Release(1) && lease::ResourcesReturned(1));
    Tick();
    hides = restores = 0;
    // フレーム間の連打は最後の所有状態で処理する。
    assert(lease::Acquire(1)); assert(lease::Release(1)); assert(lease::ResourcesReturned(1));
    Tick(); assert(hides == 0);
    assert(lease::Acquire(1)); assert(lease::Release(1)); assert(lease::Acquire(1));
    Tick(); assert(hides == 1);
    image.map_present = image.tabs_present = false;
    Tick(); Tick(); assert(lease::Status().hidden);
    // 復帰が終わらない時は期限でfalse。フレーム接続は残す。
    assert(lease::Release(1)); assert(lease::ResourcesReturned(1));
    assert(!lease::Shutdown());
    assert(restores == 1 && after_restore > 2 && !lease::Status().drained);
    const auto before = reads;
    Tick(); assert(reads == before + 1);
    // 再度の終了要求で復帰完了まで進める。命令2は追加しない。
    finish_restore = true;
    assert(lease::Shutdown());
    assert(restores == 1 && lease::Status().drained && waits > 4);
    const auto drained = reads;
    Tick(); assert(reads == drained);
    assert(!lease::Acquire(1));
    // 強制停止で所有だけを失っても、純正画面が退場するまでは資源を返さない。
    ui::BottomScreenLease retiring;
    assert(retiring.SetCleanup(11, +[] { ++native_cleanups; return native_retired; }));
    retiring.Acquire(exclusive);
    retiring.Step({}); // 資源の返却はまだ
    retiring.RequestStop();
    retiring.Step({}); assert(native_cleanups == 1 && retiring.ResourcesPending() && !retiring.Status().drained);
    native_retired = true;
    retiring.Step({}); assert(native_cleanups == 2 && !retiring.ResourcesPending() && retiring.Status().drained);
    std::puts("test_bottom_screen_lease: OK");
}
