#include "features/island_sessions/player_search_model.hpp"
#include <cassert>
#include <cstdio>

namespace d = gohan::features::island_sessions::player_search::detail;
using gohan::game::island_sessions::Reception;
constexpr std::uint32_t Target=0xABCDEF12, Self=0x11112222;
constexpr std::uint32_t Room1=0xFFFFFFFF, Room2=0x80000000;
d::Edit Enter(d::Editor &e,std::uint32_t v) {
    d::Edit result=d::Edit::Changed;
    for (unsigned i=0;i<8;++i) {
        const auto n=(v>>(28-4*i))&15u;
        assert(e.Decide(int(n/4+1),Self)==d::Edit::Changed);
        result=e.Decide(int(n%4+1),Self);
    }
    return result;
}
int main() {
    d::Editor e;
    // 符号付き整数にしない。重複、自己、両半分ゼロ、ゼロ島を拒否する。
    assert(Enter(e,Self)==d::Edit::Invalid);
    assert(Enter(e,0x0000FFFF)==d::Edit::Invalid);
    assert(e.Decide(1,Self)==d::Edit::Changed);
    assert(e.Decide(2,Self)==d::Edit::Changed && e.value==1 && e.digits==1);
    assert(e.Decide(0,Self)==d::Edit::Changed && !e.value && !e.digits);
    assert(Enter(e,Target)==d::Edit::Changed && e.entry==d::Entry::Room);
    assert(Enter(e,0)==d::Edit::Invalid);
    assert(Enter(e,Room1)==d::Edit::Changed && e.plan.count==1);
    assert(e.Decide(0,Self)==d::Edit::Changed);
    assert(Enter(e,Room1)==d::Edit::Invalid && e.plan.count==1);
    assert(Enter(e,Room2)==d::Edit::Changed && e.plan.count==2);
    assert(e.Decide(0,Self)==d::Edit::Changed);
    assert(Enter(e,3)==d::Edit::Changed);
    assert(e.Decide(0,Self)==d::Edit::Changed);
    assert(Enter(e,4)==d::Edit::Changed && e.plan.count==4);
    assert(e.Decide(0,Self)==d::Edit::Confirm);
    assert(e.plan.target==Target && e.plan.Current()==Room1);
    d::Session out;
    const d::Session a{Room1,1,4,Reception::Open}, b{Room2,2,4,Reception::Open};
    assert(!d::Select(e.plan,{&b,1},out));
    d::Session dup[]{a,a};
    assert(!d::Select(e.plan,dup,out) && !out.id);
    auto full=a; full.players=4;
    assert(!d::Select(e.plan,{&full,1},out));
    assert(d::Select(e.plan,{&a,1},out) && out.id==Room1);
    e.plan.Next(); assert(e.plan.Current()==Room2);
    assert(!d::Select(e.plan,{&a,1},out));
    assert(d::Select(e.plan,{&b,1},out) && out.id==Room2);
    e.plan.Next(); e.plan.Next(); e.plan.Next();
    assert(e.plan.Current()==Room1);

    d::MatchWatch w;
    d::Sample s{Room2,0,3,3,true,{Self,Target,0,0}};
    assert(w.Read(e.plan,s,0)==d::Evidence::Waiting); // 別室
    s.session=Room1; s.ids[0]=Target; s.ids[1]=Self; // 自分は一致に使わない
    assert(w.Read(e.plan,s,10)==d::Evidence::Waiting);
    s.ids[1]=Target; s.ready=1; s.complete=false;
    assert(w.Read(e.plan,s,5000)==d::Evidence::Waiting);
    s.ready=3;
    assert(w.Read(e.plan,s,5001)==d::Evidence::Match); // 準備済みの相手だけ
    w.Reset(); s.ids={Self,0x12345678,0,0}; s.complete=true;
    const std::uint32_t start=0xFFFFFFFF-500;
    assert(w.Read(e.plan,s,start)==d::Evidence::Waiting);
    assert(w.Read(e.plan,s,start+2999)==d::Evidence::Waiting);
    s.ids[1]=0x12345679;
    assert(w.Read(e.plan,s,start+3000)==d::Evidence::Waiting); // 変化で時計をリセット
    assert(w.Read(e.plan,s,start+5999)==d::Evidence::Waiting);
    assert(w.Read(e.plan,s,start+6000)==d::Evidence::NotFound);
    s.ready=1; s.complete=false;
    assert(w.Read(e.plan,s,start+7000)==d::Evidence::Waiting);
    d::Editor cancelled; assert(cancelled.Decide(5,Self)==d::Edit::Cancel);
    std::puts("island player search: explicit IDs, input, rotation, ready/peer evidence, cancellation OK");
}
