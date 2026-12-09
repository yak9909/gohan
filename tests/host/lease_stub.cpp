// host の試験だけ: 下画面の貸し出しの代役。頼むとすぐ借りられ、返すとすぐ戻る。
#include "ui/lease/bottom_screen_lease.hpp"

namespace gohan::ui::bottom_screen_lease {
namespace {
std::uint32_t owners = 0;
}
bool ConfigureCleanup(unsigned, BottomScreenLease::Cleanup) { return true; }
bool Acquire(std::uint32_t o, bool) { owners |= o; return true; }
bool Release(std::uint32_t o) { owners &= ~o; return true; }
bool ResourcesReturned(std::uint32_t) { return true; }
bool Wire() { return true; }
bool Shutdown() { return true; }
LeaseStatus Status() {
    LeaseStatus s;
    s.requested = s.hidden = owners != 0;
    s.stage = owners ? LeaseStage::Hidden : LeaseStage::Shown;
    return s;
}
} // namespace gohan::ui::bottom_screen_lease
