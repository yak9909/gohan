#include "game/island_session_clock.hpp"
#include <3ds.h>

namespace gohan::game::island_sessions {
std::uint32_t Milliseconds() { return static_cast<std::uint32_t>(svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000)); }
}
