#include "game/island_identity_model.hpp"
#include "game/island_test_observe_model.hpp"
#include "game/island_session_clock.hpp"
#include <cassert>
#include <cstdio>

namespace identity = gohan::game::island_identity;
namespace iddetail = identity::detail;
namespace observe = gohan::game::island_test_observe;
namespace trace = observe::detail;
using observe::Event;

namespace {
constexpr std::array<char16_t, 9> Name{u'A', u'B', 0};
constexpr std::uint32_t Room = 0x12345678;
struct Source {
    iddetail::Context context{1, 2, 3, 4, 5, 6, 7, Room, 0x68, 0, 3, 3, true};
    std::array<iddetail::Slot, 4> values{{
        {7, 8, iddetail::MakeResident(0x00100001, Name)},
        {9, 4, iddetail::MakeResident(0x00110002, Name)},
        {10, 5, iddetail::MakeResident(0x00120003, Name)},
        {11, 6, iddetail::MakeResident(0x00130004, Name)}
    }};
    unsigned reads = 0, contexts = 0;
    bool changing = false, unstable = false;
    iddetail::Context Current() {
        auto result = context;
        if (++contexts == 2 && unstable) ++result.id;
        return result;
    }
    iddetail::Slot Player(const iddetail::Context &, unsigned slot) {
        ++reads;
        auto result = values[slot];
        if (changing && slot == 1 && reads == 4) ++result.resident.id;
        return result;
    }
};
Source source;
std::uint32_t now = 0;
unsigned requests = 0;
}
namespace gohan::game::island_sessions {
std::uint32_t Milliseconds() { return now; }
}
namespace gohan::game::island_identity {
bool ReadVerified(VerifiedSnapshot &out, std::uint32_t expected) {
    ++requests;
    source.reads = source.contexts = 0;
    return detail::CollectVerified(source, out, expected);
}
}

int main() {
    identity::VerifiedSnapshot v{};
    assert(!v.Complete());
    assert(!iddetail::CollectVerified(source, v, Room + 1) && source.reads == 0 && !v.snapshot.session);
    source = {};
    assert(iddetail::CollectVerified(source, v, Room) && v.Complete() && v.ready == 3 && v.Eligible() == 3);
    source = {}; source.context.registered = 7;
    assert(iddetail::CollectVerified(source, v, Room) && !v.Complete() && v.ready == 3);
    source = {}; source.context.active = 1;
    assert(iddetail::CollectVerified(source, v, Room) && !v.Complete() && v.ready == 1);
    source = {}; source.values[1].mapping = 8;
    assert(iddetail::CollectVerified(source, v, Room) && !v.Complete() && v.ready == 1);
    source = {}; source.values[0].resident = {};
    assert(iddetail::CollectVerified(source, v, Room) && !v.Complete() && v.ready == 2);
    source = {}; source.changing = true;
    assert(iddetail::CollectVerified(source, v, Room) && !v.Complete() && v.ready == 1);
    source = {}; source.unstable = true;
    assert(!iddetail::CollectVerified(source, v, Room) && !v.snapshot.session && !v.ready);
    source = {}; source.context.active = source.context.registered = 1;
    assert(iddetail::CollectVerified(source, v, Room) && v.Complete() && v.ready == 1);

    // 実イベントは匿名の成立／枠の変化だけ。同じ観測の繰返しはリングを増やさない。
    observe::Trace t{};
    trace::Clear(t, 0xFFFFFFF0u);
    trace::Observe(t, 5, trace::Anonymous(v));
    assert(t.count == 2 && t.entries[0].event == Event::Entered && t.entries[1].event == Event::Received);
    assert(t.entries[0].elapsed == 21 && t.entries[1].flags == 3);
    trace::Observe(t, 6, trace::Anonymous(v)); assert(t.count == 2);
    source = {}; source.values[1].mapping = 8;
    assert(iddetail::CollectVerified(source, v, Room) && !v.Complete());
    trace::Observe(t, 7, trace::Anonymous(v));
    assert(t.count == 3 && t.entries[2].event == Event::PeerMaskAdded);
    source = {}; assert(iddetail::CollectVerified(source, v, Room));
    trace::Observe(t, 8, trace::Anonymous(v));
    assert(t.count == 4 && t.entries[3].event == Event::Received);
    source = {}; source.context.registered = source.context.active = 1;
    assert(iddetail::CollectVerified(source, v, Room));
    trace::Observe(t, 9, trace::Anonymous(v));
    assert(t.count == 6 && t.entries[4].event == Event::PeerMaskReduced && t.entries[5].event == Event::ReadinessLost);
    trace::Observe(t, 10, {});
    assert(t.count == 7 && t.entries[6].event == Event::IdentityUnavailable);
    for (const auto &entry : t.entries) assert(entry.event != Event::ExitComplete);
    // 明示された純正の排出完了だけ記録する。リング上限と時刻の周回を確認。
    trace::RecordEvent(t, 11, Event::ExitComplete); assert(t.entries[7].event == Event::ExitComplete);
    for (unsigned i = 0; i < 100; ++i) trace::RecordEvent(t, 12+i, Event::Start);
    assert(t.count == observe::Capacity && t.next == 108 % observe::Capacity);
    for (const auto &entry : t.entries) assert(entry.event == Event::Start && entry.elapsed < 200);

    // DEV実API。走査中の無指定観測を止め、同意部屋と違うContextを住人読取前に拒否。
    now = 100; observe::Clear();
    observe::SetScanning(true);
    source = {}; observe::Step(); assert(!requests && !observe::island_test_trace.count);
    observe::Mark(Event::Start);
    now = 101; observe::Step(Room + 1);
    assert(requests == 1 && !source.reads && observe::island_test_trace.count == 1);
    now = 102; observe::Step(Room);
    assert(requests == 2 && source.reads == 4 && observe::island_test_trace.count == 3);
    now = 103; observe::Step(Room);
    assert(observe::island_test_trace.count == 3);
    observe::Mark(Event::CancelRequested);
    observe::Step(Room + 1);
    assert(observe::island_test_trace.count == 5 && !source.reads);
    observe::Mark(Event::ExitComplete);
    observe::SetScanning(false);
    now = 104; observe::Step();
    assert(requests == 5 && observe::island_test_trace.count == 8);
    observe::Trace copy{};
    assert(observe::CopyTrace(copy) && copy.count==8);
    observe::Clear();
    assert(observe::CopyTrace(copy) && !copy.count);
    std::puts("island observe: verified roster, explicit session restriction, anonymous timeline, cancel/exit, ring wrap OK");
}
