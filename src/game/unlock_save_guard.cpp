#include "game/unlock_save_guard.hpp"
#include "game/unlock_machine_boat_owner.hpp"

namespace gohan::game::unlock_save_guard {
namespace { bool ready = false; }
bool Wire() { return ready = save_unlock::VerifyOwner(); }
void Shutdown() { ready = false; }
bool Allowed() { return ready && bool(save_unlock::Current()); }
} // namespace gohan::game::unlock_save_guard
