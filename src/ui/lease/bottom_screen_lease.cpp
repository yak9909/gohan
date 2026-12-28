#include "ui/lease/bottom_screen_lease.hpp"
#include "core/frame.hpp"
#include "core/mailbox.hpp"
#include "core/sync.hpp"
namespace gohan::ui::bottom_screen_lease {
namespace {
// handover は手渡しの回数（増えたら一度だけ手渡す）。
struct Request {
    std::uint32_t owners = 0, chat = 0, returned = 0, handover = 0;
    std::uint32_t exclusive = 0, serial = 0;
    bool stop = false;
};
BottomScreenLease lease;
Request desired;
core::Mailbox<Request> requests;
core::Mailbox<LeaseStatus> published;
std::uint32_t request_generation = 0;
std::uint32_t applied_owners = 0, applied_chat = 0, applied_handover = 0, applied_serial = 0;
bool wired = false;
core::SpinMutex request_mutex, status_mutex;
// ゲームのフレームや終了の合図から呼ぶ排他入口は、他スレッドを待たない。
class TryRequestLock {
  public:
    TryRequestLock() : locked_(request_mutex.TryLock()) {}
    ~TryRequestLock() { if (locked_) request_mutex.Unlock(); }
    explicit operator bool() const { return locked_; }
  private:
    bool locked_;
};
void ClearExclusive(Request &next) {
    if (!(next.owners & next.exclusive) && (next.returned & next.exclusive) == next.exclusive)
        next.exclusive = 0;
}
bool Publish(Request next) {
    next.serial = desired.serial + 1;
    if (!next.serial) ++next.serial;
    if (!requests.TryPublish(next)) return false;
    desired = next; return true;
}
void FrameStep() {
    Request request;
    if (requests.ReadIfNew(request, request_generation) == core::MailRead::Updated) {
        lease.Release(applied_owners & ~request.owners);
        const auto changed = (request.owners & ~applied_owners) | (request.owners & (request.chat ^ applied_chat));
        lease.Acquire(changed & ~request.chat);
        lease.Acquire(changed & request.chat, true);
        lease.ResourcesReturned(request.returned);
        if (request.handover != applied_handover) { lease.HandOver(0); applied_handover = request.handover; }
        if (request.stop) lease.RequestStop();
        applied_owners = request.owners; applied_chat = request.chat; applied_serial = request.serial;
    }
    switch (lease.Step(game::ReadBottomScreen())) {
    case LeaseCommand::HideMap: case LeaseCommand::HideOther: case LeaseCommand::HideTab:
        game::HideBottomScreen(); break;
    case LeaseCommand::CloseMenu: game::CloseBottomMenu(); break;
    case LeaseCommand::CloseChat: game::CloseBottomChat(); break;
    case LeaseCommand::Restore: game::HoldFieldReturn(false); game::RestoreBottomScreen(); break;
    case LeaseCommand::Resume: game::ResumeFieldReturn(); break;
    case LeaseCommand::SettleParked: game::SettleParkedField(); break;
    case LeaseCommand::CloseKeyboard: game::CloseBottomKeyboard(); break;
    case LeaseCommand::CloseScreen: game::RequestBottomScreenClose(); break;
    case LeaseCommand::ClearClose: game::ClearBottomScreenClose(); break;
    case LeaseCommand::None: break;
    }
    game::HoldFieldReturn(lease.Holding());
    auto status = lease.Status();
    status.request_serial = applied_serial;
    published.TryPublish(status);
}
}
bool ConfigureCleanup(unsigned owner, BottomScreenLease::Cleanup cleanup) {
    return !wired && lease.SetCleanup(owner, cleanup);
}
bool Acquire(std::uint32_t owners, bool over_chat) {
    core::LockGuard lock(request_mutex);
    if (desired.stop || (desired.exclusive && (owners != desired.exclusive || over_chat))) return false;
    auto next = desired; next.owners |= owners; next.returned &= ~owners;
    if (over_chat) next.chat |= owners; else next.chat &= ~owners;
    return Publish(next);
}
bool AcquireExclusive(std::uint32_t owner) {
    if (!owner || (owner & (owner - 1))) return false;
    TryRequestLock lock;
    if (!lock || !wired || desired.stop || desired.owners || desired.exclusive) return false;
    LeaseStatus status;
    std::uint32_t generation = 0;
    if (published.ReadIfNew(status, generation) != core::MailRead::Updated ||
        status.request_serial != desired.serial || !status.drained || !status.restored || status.requested || status.stopping) return false;
    auto next = desired; next.exclusive = owner; next.owners = owner; next.returned &= ~owner; next.chat &= ~owner;
    return Publish(next);
}
bool ReleaseExclusive(std::uint32_t owner) {
    if (!owner || (owner & (owner - 1))) return false;
    TryRequestLock lock;
    if (!lock) return false;
    if (!desired.exclusive) return !(desired.owners & owner);
    if (desired.exclusive != owner) return false;
    auto next = desired;
    next.owners &= ~owner; next.chat &= ~owner; next.returned |= owner; next.exclusive = 0;
    return Publish(next);
}
bool Release(std::uint32_t owners) {
    core::LockGuard lock(request_mutex);
    auto next = desired; next.owners &= ~owners; next.chat &= ~owners; ClearExclusive(next); return Publish(next);
}
bool HandOver(std::uint32_t owners) {
    core::LockGuard lock(request_mutex);
    if (desired.stop || desired.exclusive) return false;
    auto next = desired;
    next.owners &= ~owners; next.chat &= ~owners; next.returned |= owners; ++next.handover;
    return Publish(next);
}
bool ResourcesReturned(std::uint32_t owners) {
    core::LockGuard lock(request_mutex);
    auto next = desired; next.returned |= owners; ClearExclusive(next); return Publish(next);
}
bool Wire() {
    if (wired) return true;
    // 差し込みが導入できなくても貸し出しは従来の手順（地図を戻してから退場）で動く。
    game::WireFieldReturnHold();
    const auto change = core::frame::Global().Add(FrameStep, 110);
    wired = change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged;
    if (!wired) game::ShutdownFieldReturnHold();
    return wired;
}
bool Shutdown() {
    std::uint32_t pending = 0, returned = 0;
    for (unsigned n = 0;; ++n) {
        bool sent;
        {
            core::LockGuard lock(request_mutex);
            pending |= desired.owners;
            auto next = desired; next.stop = true; next.owners = next.chat = 0;
            sent = Publish(next);
            if (sent) returned = next.returned;
        }
        if (sent) break;
        if (n == 100) return false;
        game::BottomScreenWait(1);
    }
    if (!wired) {
        // Wire が失敗していればゲームの参照はまだ作れない。CPU 側の所有分だけ片付ける。
        lease.Acquire(pending);
        lease.ResourcesReturned(returned);
        lease.RequestStop();
        for (unsigned n = 0; n < 200; ++n) {
            lease.Step({});
            if (lease.Status().drained) return true;
            game::BottomScreenWait(10);
        }
        return false;
    }
    LeaseStatus state;
    std::uint32_t generation = 0;
    // 旧来の終了待ちと同じ約90フレーム。復帰途中なら接続を残す。
    for (unsigned waited = 0; waited <= 90; ++waited) {
        if (published.ReadIfNew(state, generation) == core::MailRead::Updated && state.drained &&
            state.stopping) {
            // 要求を読んだフレームからのみ排出完了を通知する。
            // 排出済みなら止めた切り替えは残っていない（Resume の後に Shown へ戻っている）。
            core::frame::Global().Remove(FrameStep); game::ShutdownFieldReturnHold(); wired = false; return true;
        }
        if (waited != 90) game::BottomScreenWait(17);
    }
    return false;
}
LeaseStatus Status() {
    core::LockGuard lock(status_mutex);
    static LeaseStatus last;
    static std::uint32_t generation = 0;
    published.ReadIfNew(last, generation); return last;
}
} // namespace gohan::ui::bottom_screen_lease
