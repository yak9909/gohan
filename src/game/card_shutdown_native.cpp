#include "game/card_shutdown.hpp"
#include "game/card_lifecycle.hpp"
#include <CTRPluginFrameworkImpl/Graphics/OSDImpl.hpp>
#include <CTRPluginFrameworkImpl/System/ProcessImpl.hpp>

namespace gohan::game::card {
namespace {
// 通常のProcess::Pauseは描画完了を待つ。終了の最終段ではその待ちを通さない。
bool AlreadyStopped() { return CTRPluginFramework::OSDImpl::IsFramePaused; }
void Lock() { CTRPluginFramework::ProcessImpl::LockGameThreads(); }
void Unlock() {
    if (!CTRPluginFramework::OSDImpl::IsFramePaused) CTRPluginFramework::ProcessImpl::UnlockGameThreads();
}
void Wait() { svcSleepThread(1000000); }
const StopBackend backend{AlreadyStopped, Lock, Unlock, ActiveCallbacks, Wait};
}
bool FinishStopped(void (*finish)()) { return FinishStoppedWith(backend, finish); }
} // namespace gohan::game::card
