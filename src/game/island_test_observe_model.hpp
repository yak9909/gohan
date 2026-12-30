#pragma once
#include "game/island_test_observe.hpp"
#include "game/island_identity.hpp"

namespace gohan::game::island_test_observe::detail {
struct State {
    std::uint8_t roster = 0, readyOwn = 0, flags = 0;
    constexpr bool Island() const { return flags & 1u; }
    constexpr unsigned Eligible() const {
        return (roster & (roster >> 4) & 15u) | (readyOwn >> 4);
    }
    bool operator==(const State &) const = default;
};
constexpr State Anonymous(const island_identity::VerifiedSnapshot &value) {
    if (!value.snapshot.session || value.own >= 4 || value.registered > 15 || value.active > 15 || value.ready > 15)
        return {};
    return {static_cast<std::uint8_t>(value.registered | (value.active << 4)),
        static_cast<std::uint8_t>(value.ready | (1u << (4 + value.own))),
        static_cast<std::uint8_t>(1u | (value.Complete() ? 2u : 0u))};
}
inline void Clear(Trace &trace, std::uint32_t now) {
    trace = {};
    trace.base = now;
    trace.started = true;
}
inline void RecordEvent(Trace &trace, std::uint32_t now, Event event) {
    if (event == Event::None) return;
    if (!trace.started) Clear(trace, now);
    trace.entries[trace.next] = {now - trace.base, event, trace.roster, trace.readyOwn, trace.flags};
    trace.next = (trace.next + 1u) % Capacity;
    if (trace.count < Capacity) ++trace.count;
}
inline void Observe(Trace &trace, std::uint32_t now, State state) {
    if (!trace.started) Clear(trace, now);
    const State old{trace.roster, trace.readyOwn, trace.flags};
    if (old == state) return;
    trace.roster = state.roster; trace.readyOwn = state.readyOwn; trace.flags = state.flags;
    if (!state.Island()) {
        if (old.Island()) RecordEvent(trace, now, Event::IdentityUnavailable);
        return;
    }
    if (!old.Island()) RecordEvent(trace, now, Event::Entered);
    else {
        // 枠の増減だけを報告し、正常な参加・退出や本人を断定しない。
        if (old.Eligible() & ~state.Eligible()) RecordEvent(trace, now, Event::PeerMaskReduced);
        if (state.Eligible() & ~old.Eligible()) RecordEvent(trace, now, Event::PeerMaskAdded);
        if ((old.readyOwn & 15u) & ~(state.readyOwn & 15u)) RecordEvent(trace, now, Event::ReadinessLost);
    }
    if (((state.readyOwn & 15u) & ~(old.readyOwn & 15u)) || ((state.flags & 2u) && !(old.flags & 2u)))
        RecordEvent(trace, now, Event::Received);
}
}
