#include "game/reaction_book_model.hpp"
#include <array>
#include <cassert>
#include <cstdio>

namespace m=gohan::game::reaction_book::detail;
int main() {
    std::array<unsigned,65> seen{};
    for (auto id:m::Normal) { assert(id>0 && id<65); ++seen[id]; }
    for (auto id:m::Extra) { assert(id>0 && id<65); ++seen[id]; }
    for (unsigned id=1;id<=64;++id) assert(seen[id]==1);
    assert(!seen[0]);
    m::Pages pages;
    assert(pages.current==0 && !pages.Hidden() && pages.Physical()==0 && !pages.CanTurn(-1,false));
    assert(pages.Turn(1,true) && pages.current==1 && pages.Physical()==1 && pages.lastNormal==1);
    assert(!pages.CanTurn(1,true) && !pages.Turn(1,true)); // 通常枠のドラッグで追加枠へ入れない
    assert(pages.Turn(1) && pages.Hidden() && pages.current==2 && pages.Physical()==0 && pages.side[0]==2);
    assert(pages.lastNormal==1 && pages.side[1]==1);
    for (unsigned i=0;i<20;++i) assert(pages.Id(i)==m::Extra[i] && !pages.Id(i+20));
    assert(!pages.Turn(-1,true) && !pages.Turn(1,true));
    assert(pages.Turn(1) && pages.current==3 && pages.Physical()==1 && pages.side[1]==3);
    assert(!pages.Turn(1));
    for (unsigned i=0;i<4;++i) assert(pages.Id(i+20)==m::Extra[i+20]);
    for (unsigned i=24;i<=41;++i) assert(!pages.Id(i));
    assert(!pages.Id(0) && !pages.Id(0xFFFFFFFF));
    assert(pages.Turn(-1) && pages.Hidden() && pages.current==2 && pages.Physical()==0);
    assert(pages.Turn(-1) && !pages.Hidden() && pages.current==1 && pages.lastNormal==1);
    assert(pages.side[0]==2); // 切り替えアニメ中の出ていく面を保つ
    pages.Settled();
    assert(pages.side[0]==0 && pages.side[1]==1);
    assert(pages.Turn(-1,true) && pages.current==0 && pages.lastNormal==0);
    pages.Begin(1); // 前回の純正右ページから再度入場
    assert(pages.Physical()==1 && !pages.Hidden() && !pages.Id(20));
    assert(pages.Turn(1) && pages.lastNormal==1);
    pages.Begin(0); // 取消・退場後の別画面では通常ページから開始
    assert(pages.current==0 && pages.side[0]==0 && pages.side[1]==1);
    for (unsigned p=0;p<6;++p)
        for (unsigned i=0;i<25;++i)
            if (p<2 || p>=4 || i>=20 || (p==3 && i>=4)) assert(!m::ExtraId(p,i));
    std::array<unsigned,m::IconPixels> locations{};
    for (unsigned y=0;y<32;++y)
        for (unsigned x=0;x<32;++x) { auto i=m::Morton(x,y); assert(i<locations.size()); ++locations[i]; }
    for (auto n:locations) assert(n==1);
    std::array<std::array<std::uint16_t,m::IconPixels>,24> icons{};
    for (unsigned i=0;i<icons.size();++i) {
        m::MakeIcon(icons[i].data(),m::Extra[i]);
        unsigned letters=0;
        for (unsigned y=0;y<32;++y)
            for (unsigned x=0;x<32;++x) {
                const auto pixel=icons[i][m::Morton(x,31-y)];
                assert(pixel==m::IconPixel(m::Extra[i],x,y));
                letters+=pixel==0xFF8F;
            }
        assert(letters>32);
        for (unsigned j=0;j<i;++j) assert(icons[j]!=icons[i]);
    }
    std::puts("reaction book: 40 normal + 24 extra, page navigation, drag isolation, immutable unique icons OK");
}
