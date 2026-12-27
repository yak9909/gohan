#include "game/card_shutdown.hpp"

namespace gohan::game::card {
bool FinishStoppedWith(const StopBackend &backend, void (*finish)()) {
    for (unsigned n = 0; n < StopAttempts; ++n) {
        const bool own = !backend.alreadyStopped();
        if (own) backend.lock();
        const bool quiet = backend.active() == 0;
        // 元々停止中のゲームを勝手に再開しない。停止が続いても終了を無期限に待たない。
        if (quiet || !own || n + 1 == StopAttempts) {
            finish();
            if (own) backend.unlock();
            return quiet;
        }
        backend.unlock();
        backend.wait();
    }
    return false;
}
} // namespace gohan::game::card
