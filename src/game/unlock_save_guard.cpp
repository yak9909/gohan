#include "game/unlock_save_guard.hpp"
#include "game/unlock_machine_boat_owner.hpp"

namespace gohan::game::unlock_save_guard {
namespace { bool ready = false; }
bool Wire() { return ready = save_unlock::VerifyOwner(); }
void Shutdown() { ready = false; }
Refusal Check(Phase phase) {
    if (!ready) return Refusal::Unavailable;
    Refusal why = Refusal::Unavailable;
    return save_unlock::Current(phase, &why) ? Refusal::None : why;
}
} // namespace gohan::game::unlock_save_guard
