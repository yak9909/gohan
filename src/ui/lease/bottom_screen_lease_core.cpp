#include "ui/lease/bottom_screen_lease.hpp"
namespace gohan::ui {
bool BottomScreenLease::SetCleanup(unsigned owner, Cleanup cleanup) {
    if (owner >= 32 || owners_ || pending_) return false;
    cleanup_[owner] = cleanup; return true;
}
void BottomScreenLease::Acquire(std::uint32_t owners, bool over_chat) {
    if (stopping_) return;
    owners_ |= owners; pending_ |= owners;
    if (over_chat) chat_ |= owners; else chat_ &= ~owners;
}
void BottomScreenLease::Release(std::uint32_t owners) { owners_ &= ~owners; chat_ &= ~owners; }
void BottomScreenLease::HandOver(std::uint32_t owners) { Release(owners); machine_.HandOver(); }
void BottomScreenLease::ResourcesReturned(std::uint32_t owners) { pending_ &= ~owners; }
void BottomScreenLease::RequestStop() {
    stopping_ = true; owners_ = chat_ = 0; machine_.Shutdown();
}
LeaseCommand BottomScreenLease::Step(const game::BottomScreenSnapshot &s) {
    for (unsigned i = 0; i < 32; ++i) {
        const auto bit = std::uint32_t(1) << i;
        if ((pending_ & bit) && !(owners_ & bit) && cleanup_[i] && cleanup_[i]()) pending_ &= ~bit;
    }
    LeaseProbe p;
    p.room = s.room; p.owners = owners_ & ~chat_;
    p.tab_settled = s.available && s.tab_settled;
    p.commands_consumed = s.commands_consumed;
    p.tab_command_consumed = s.available && s.tab_command_consumed;
    p.map_present = s.map_present; p.other_present = s.other_present;
    p.parked = s.available && s.parked; p.parked_ready = p.parked && s.parked_ready;
    p.other_close_ready = s.available && s.other_close_ready; p.keyboard_open = s.keyboard_open;
    p.close_requested = s.close_requested; p.screen_gone = s.screen_gone;
    p.menu_open = s.menu_open; p.menu_close_ready = s.menu_close_ready;
    p.chat_close_ready = s.chat_close_ready; p.field_ready = s.available && s.field_ready;
    // 部屋側の参照は退場・再表示の判定に含めない。
    p.hide_done = p.tab_settled && p.commands_consumed && !s.tabs_present && !s.map_present;
    p.game_restored = s.tabs_present || s.map_present;
    // 復帰はタブ選択・入場完了通知・タブの表示を待つ。部屋ごとの条件は追加しない。
    p.restore_done = p.tab_settled && p.commands_consumed && s.tabs_present && s.map_enter_done;
    p.resources_returned = !pending_;
    return machine_.Step(p);
}
bool BottomScreenLease::Holding() const { return machine_.Holding(); }
LeaseStatus BottomScreenLease::Status() const {
    return {machine_.Stage(), machine_.Requested(), machine_.Hidden(), machine_.Restoring(),
            machine_.Restored(), !pending_ && machine_.Drained(), stopping_};
}
} // namespace gohan::ui
