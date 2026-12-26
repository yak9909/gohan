#pragma once
#include "core/sync.hpp"
#include "ui/bottom_screen_panel.hpp"

// 機能が 1 つずつ持つ下画面の画面。下画面の借り方・出入り・描くのをやめてから壊すまでの待ちは BottomScreenPanel に任せる。
// 開く・閉じる・中身への指示は、機能がゲームのスレッドから行う。Step は native_panels がゲームのフレームで回す。
// 終了の時だけ Stop・Drained を別のスレッドから呼ぶので、受け渡しは排他にする（Step は待たない）。
namespace gohan::ui {
template <class T, std::uint32_t OwnerBit> class OwnedPanel {
  public:
    OwnedPanel() : panel_(content_, OwnerBit) {}
    T &Content() { return content_; }
    void Open() { core::LockGuard lock(mutex_); panel_.Request(true); }
    void Close() { core::LockGuard lock(mutex_); panel_.Request(false); }
    void Stop() { core::LockGuard lock(mutex_); panel_.Stop(); }
    bool Drained() { core::LockGuard lock(mutex_); return panel_.Drained(); }
    bool InUse() { core::LockGuard lock(mutex_); return panel_.Wanted() || !panel_.Drained(); } // 頼んでから、片付くまで
    bool Waiting() { core::LockGuard lock(mutex_); return panel_.State() == BottomScreenPanel::Stage::Waiting; } // 下画面が空くのを待っている
    bool Cleanup() { Close(); return Drained(); }
    void Step(const LeaseStatus &status) {
        if (!mutex_.TryLock()) return;
        panel_.Step(status);
        mutex_.Unlock();
    }
  private:
    core::SpinMutex mutex_;
    T content_;
    BottomScreenPanel panel_;
};
} // namespace gohan::ui
