#pragma once
#include "ui/lease/lease_machine.hpp"
#include "game/bottom_screen.hpp"
namespace gohan::ui {
struct LeaseStatus {
    LeaseStage stage = LeaseStage::Shown;
    bool requested = false, hidden = false, restoring = false, restored = true, drained = true, stopping = false;
};
// 要求・返却はプラグインのメインスレッド一つから呼ぶ。
// Cleanup はゲームのフレームで停止・参照の取り外しを進め、全資源を返したら true。
// 設定は Wire より前に済ませる。
class BottomScreenLease {
  public:
    using Cleanup = bool (*)();
    bool SetCleanup(unsigned owner, Cleanup cleanup);
    void Acquire(std::uint32_t owners, bool over_chat = false);
    void Release(std::uint32_t owners);
    // 持ち主を返し、隠した下画面を戻さずにゲームの画面へ渡す（ほかに持ち主がいなければ）。
    void HandOver(std::uint32_t owners);
    void ResourcesReturned(std::uint32_t owners);
    LeaseCommand Step(const game::BottomScreenSnapshot &);
    void RequestStop();
    LeaseStatus Status() const;
    bool ResourcesPending() const { return pending_ != 0; }
    // フィールドへ戻る切り替えを差し込みで止めてよいか。
    bool Holding() const;
  private:
    Cleanup cleanup_[32]{};
    LeaseMachine machine_;
    std::uint32_t owners_ = 0, chat_ = 0, pending_ = 0;
    bool stopping_ = false;
};
// 共通の毎フレーム接続。複数の利用者は owner ビットを分ける。
// 資源の返却とフィールドの復帰を待つ。期限内に戻らなければ false。
namespace bottom_screen_lease {
bool ConfigureCleanup(unsigned owner, BottomScreenLease::Cleanup);
bool Acquire(std::uint32_t owners, bool over_chat = false);
bool Release(std::uint32_t owners);
// 資源の返却も含む。資源を持たない持ち主（ゲームの画面を開く物）が使う。
bool HandOver(std::uint32_t owners);
bool ResourcesReturned(std::uint32_t owners);
bool Wire();
bool Shutdown();
LeaseStatus Status();
}
} // namespace gohan::ui
