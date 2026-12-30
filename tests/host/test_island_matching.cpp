#include "game/island_matching_model.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::island_matching::detail;
namespace {
constexpr Address Heap=0x1000, Obj=0x2000, Other=0x3000;
struct Fake {
    Loan loan;
    Pair pair;
    Address heap=Heap, scene=0x4000;
    std::uint8_t room_id=0;
    bool stable=true, station=false, connected=true, room=true, valid=true, busy=false;
    unsigned creates=0, destroys=0;

    bool Prepare() {
        if (!stable) return false;
        loan.Observe(pair,scene,room_id);
        if (pair.Complete() && valid) return true;
        if (!loan.CanCreate(pair,!station) || !connected || !room) return false;
        ++creates;
        pair={Obj,Obj};
        return loan.Record(pair,Obj,heap,scene,room_id) && valid;
    }
    bool Release() {
        if (busy) return false;
        const auto action=loan.Decide(pair,heap,scene,room_id,valid,stable,station);
        if (action==Return::Done) return true;
        if (action==Return::Wait) return false;
        ++destroys;
        pair={};
        loan.Observe(pair,scene,room_id);
        return !loan.object;
    }
};
}
int main() {
    Fake f;
    assert(f.Prepare() && f.creates==1 && f.loan.object==Obj);
    f.busy=true;
    assert(!f.Release() && f.pair.Complete());
    assert(f.Prepare() && f.creates==1);
    f.busy=false;
    f.stable=false;
    assert(!f.Release() && f.destroys==0 && f.loan.object==Obj);
    f.stable=true;
    assert(f.Release() && f.destroys==1 && f.pair.Empty());
    assert(f.Release() && f.destroys==1);
    assert(f.Prepare() && f.creates==2);
    // 交換された純正資源を解放しない。
    f.pair={Other,Other};
    assert(f.Release() && f.destroys==1 && f.pair.object==Other);
    assert(f.Prepare() && f.creates==2 && !f.loan.object);
    assert(f.Release() && f.pair.object==Other);
    // 破棄途中の不完全なpairを上書きしない。
    f.pair={Other,0};
    assert(!f.Prepare() && f.creates==2);
    f.pair={Other,Obj};
    assert(!f.Prepare());
    f.pair={};
    f.connected=false;
    assert(!f.Prepare());
    f.connected=true;
    f.room=false;
    assert(!f.Prepare());
    f.room=true;
    f.station=true;
    assert(!f.Prepare());
    f.station=false;
    assert(f.Prepare());
    f.pair={Obj,0};
    assert(!f.Release() && f.loan.object==Obj);
    assert(!f.Prepare());
    f.pair={Obj,Obj};
    f.valid=false;
    assert(!f.Release() && f.loan.object==Obj);
    f.valid=true;
    f.heap=0;
    assert(!f.Release());
    f.heap=Heap;
    f.station=true;
    assert(f.Release() && f.destroys==1 && f.pair.Complete() && !f.loan.object);
    assert(f.Prepare() && f.Release());
    // 純正heapが先に全解放した場合は引渡しのみ。
    f.station=false;
    f.pair={};
    assert(f.Prepare());
    f.pair={};
    assert(f.Release() && f.destroys==1);
    // 現在のheapが交代した時は旧heapへの解放を行わない。
    assert(f.Prepare());
    f.heap=Other;
    assert(f.Release() && f.destroys==1 && !f.loan.object);
    // 同じheap/instanceの番地でも場面の交代を検出して引き渡す。
    f.heap=Heap; f.pair={};
    assert(f.Prepare());
    f.stable=false; f.scene=0x5000;
    assert(!f.Release() && f.loan.object==Obj);
    f.stable=true;
    assert(f.Release() && f.destroys==1 && f.pair.Complete() && !f.loan.object);
    assert(f.Prepare() && !f.loan.object);
    f.pair={};
    assert(f.Prepare());
    ++f.room_id;
    assert(f.Release() && f.destroys==1 && f.pair.Complete());
    f.pair={};
    assert(f.Prepare());
    ++f.room_id;
    assert(f.Prepare() && !f.loan.object && f.Release() && f.destroys==1);
    Loan invalid;
    assert(!invalid.Record({Obj,Other},Obj,Heap,0x4000,0));
    assert(!invalid.Record({Obj,Obj},Other,Heap,0x4000,0));
    assert(!invalid.Record({Obj,Obj},Obj,0,0x4000,0));
    std::puts("island matching: owned/borrowed, busy, retry, transition, replacement and native handoff OK");
}
