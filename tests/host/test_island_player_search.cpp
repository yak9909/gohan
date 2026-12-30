#include "game/island_keyboard.hpp"
#include "features/island_sessions/player_search_model.hpp"
#include <cassert>
#include <cstdio>

namespace d = gohan::features::island_sessions::player_search::detail;
using gohan::game::island_sessions::Reception;
constexpr std::uint32_t Target=0xABCDEF12, Self=0x11112222;
constexpr std::uint32_t Room1=0xFFFFFFFF, Room2=0x80000000;
int main() {
    using gohan::game::island_keyboard::Parse;
    static_assert(Parse(u"12Ａｂ003f")==0x12AB003F);
    static_assert(!Parse(u"12AB003") && !Parse(u"12AB003F0") && !Parse(u"12AB003G"));
    d::Editor e;
    assert(!e.Submit(Self,Self) && !e.Submit(0x0000FFFF,Self));
    assert(e.Submit(Target,Self));
    d::Session out;
    const d::Session a{Room1,1,4,Reception::Open}, b{Room2,2,4,Reception::Open};
    d::Session dup[]{a,a};
    assert(!d::Select(e.plan,dup,out) && !out.id);
    auto full=a; full.players=4;
    assert(!d::Select(e.plan,{&full,1},out));
    d::Session rows[]{full,b};
    assert(d::Select(e.plan,rows,out) && out.id==Room2);
    e.plan.Next();
    rows[0]=a;
    assert(d::Select(e.plan,rows,out) && out.id==Room1);
    e.plan.Next();
    assert(d::Select(e.plan,rows,out) && out.id==Room2);
    e.plan.Next();
    assert(d::Select(e.plan,rows,out) && out.id==Room1);
    d::Editor all;
    assert(all.Submit(Target,Self));
    std::array<d::Session,d::MaxRooms> many{};
    for (unsigned i=0;i<many.size();++i) many[i]={i+1,1,4,Reception::Open};
    for (auto row:many) {
        assert(d::Select(all.plan,many,out) && out.id==row.id);
        all.plan.Next();
    }
    assert(d::Select(all.plan,many,out) && out.id==1);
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
    std::puts("island player search: all available sessions, input, rotation, ready/peer evidence, cancellation OK");
}
