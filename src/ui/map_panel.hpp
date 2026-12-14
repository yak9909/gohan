#pragma once
#include "core/sync.hpp"
#include "game/map_board.hpp"
#include "ui/bottom_screen_panel.hpp"

// マップエディターの下画面（盤面）。下画面の借り方・出入り・描くのをやめてから壊すまでの待ちは BottomScreenPanel に任せる。
// 開く・閉じる・盤面への指示は、エディターがゲームのスレッドから行う。Step は native_panels がゲームのフレームで回す。
// 終了の時だけ Stop・Drained を別のスレッドから呼ぶので、受け渡しは排他にする（Step は待たない）。
namespace gohan::ui {
class MapPanel {
  public:
    static constexpr std::uint32_t Owner = 8; // 下画面の貸し出しの持ち主のビット（片付けの番号は 3）
    MapPanel() : panel_(board_, Owner) {}
    void Open() { core::LockGuard lock(mutex_); board_.ClearFailure(); panel_.Request(true); }
    void Close() { core::LockGuard lock(mutex_); panel_.Request(false); }
    void Stop() { core::LockGuard lock(mutex_); panel_.Stop(); }
    bool Drained() { core::LockGuard lock(mutex_); return panel_.Drained(); }
    bool Cleanup() { Close(); return Drained(); }
    // 盤面への指示（ゲームのスレッドだけ）。
    game::MapBoard &Board() { return board_; }
    void Step(const LeaseStatus &status) {
        if (!mutex_.TryLock()) return;
        panel_.Step(status);
        mutex_.Unlock();
    }
  private:
    core::SpinMutex mutex_;
    game::MapBoard board_;
    BottomScreenPanel panel_;
};
} // namespace gohan::ui
