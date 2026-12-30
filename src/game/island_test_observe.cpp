#include "game/island_test_observe.hpp"
#ifdef GOHAN_DEV
#include "core/signal.hpp"
#include "game/island_test_observe_model.hpp"
#include "game/island_session_clock.hpp"

namespace gohan::game::island_test_observe {
namespace { bool scanning = false; }
[[gnu::used]] Trace island_test_trace{};
namespace {
// ゲームの記録は止めず、状態出力には完成したコピーだけを渡す。
Trace published{};
core::Signal copying;
bool pending=false;
void Publish() {
    pending=!copying.RaiseOnce();
    if (pending) return;
    published=island_test_trace;
    copying.Set(false);
}
}
bool CopyTrace(Trace &out) {
    if (!copying.RaiseOnce()) return false;
    out=published;
    copying.Set(false);
    return true;
}
void Clear() { detail::Clear(island_test_trace, island_sessions::Milliseconds()); Publish(); }
void Mark(Event event) { detail::RecordEvent(island_test_trace, island_sessions::Milliseconds(), event); Publish(); }
void SetScanning(bool value) { scanning = value; }
void Step(std::uint32_t expected) {
    if (scanning && !expected) return;
    island_identity::VerifiedSnapshot current{};
    const bool ok = island_identity::ReadVerified(current, expected);
    const auto before=island_test_trace.next;
    detail::Observe(island_test_trace, island_sessions::Milliseconds(), ok ? detail::Anonymous(current) : detail::State{});
    if (pending || before!=island_test_trace.next) Publish();
}
}
#endif
