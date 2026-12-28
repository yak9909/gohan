#include "game/island_test_observe.hpp"
#ifdef GOHAN_DEV
#include "game/island_test_observe_model.hpp"
#include "game/island_session_clock.hpp"

namespace gohan::game::island_test_observe {
namespace { bool scanning = false; }
[[gnu::used]] Trace island_test_trace{};
void Clear() { detail::Clear(island_test_trace, island_sessions::Milliseconds()); }
void Mark(Event event) { detail::RecordEvent(island_test_trace, island_sessions::Milliseconds(), event); }
void SetScanning(bool value) { scanning = value; }
void Step(std::uint32_t expected) {
    if (scanning && !expected) return;
    island_identity::VerifiedSnapshot current{};
    const bool ok = island_identity::ReadVerified(current, expected);
    detail::Observe(island_test_trace, island_sessions::Milliseconds(), ok ? detail::Anonymous(current) : detail::State{});
}
}
#endif
