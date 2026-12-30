#pragma once
#include <cstdint>

namespace gohan::game::island_matching::detail {
using Address = std::uintptr_t;
struct Pair {
    Address object=0, disposer=0;
    bool Empty() const { return !object && !disposer; }
    bool Complete() const { return object && object==disposer; }
};
enum class Return { Done, Wait, Destroy };
struct Loan {
    Address object=0, heap=0, scene=0;
    std::uint8_t room=0;
    void Observe(Pair pair, Address current_scene=0, unsigned current_room=0) {
        // 片方でも自分の値を指す間は純正の破棄途中かもしれない。
        if (object && ((pair.object!=object && pair.disposer!=object) ||
            (current_scene && (current_scene!=scene || current_room!=room)))) *this={};
    }
    bool CanCreate(Pair pair, bool allowed) {
        Observe(pair);
        return !object && pair.Empty() && allowed;
    }
    bool Record(Pair pair, Address created, Address owner, Address current_scene, std::uint8_t current_room) {
        if (!created || !owner || !current_scene || !pair.Complete() || pair.object!=created) return false;
        object=created;
        heap=owner;
        scene=current_scene;
        room=current_room;
        return true;
    }
    Return Decide(Pair pair, Address current_heap, Address current_scene, unsigned current_room,
                  bool valid, bool stable, bool station) {
        Observe(pair,stable ? current_scene : 0,current_room);
        if (!object) return Return::Done;
        if (!pair.Complete() || !stable || !current_heap || !current_scene) return Return::Wait;
        if (heap!=current_heap) { *this={}; return Return::Done; }
        if (!valid) return Return::Wait;
        if (station) { *this={}; return Return::Done; }
        return Return::Destroy;
    }
};
} // namespace gohan::game::island_matching::detail
