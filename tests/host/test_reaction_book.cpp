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
    // 実装と同じ画像準備経路。キャッシュ書き戻し前に全画素が生成済みであることも調べる。
    struct Storage {
        alignas(128) std::array<std::uint16_t,m::ImageBytes/2> pixels{};
        bool allocated=false;
        unsigned resets=0;
        void *Get() { return allocated ? pixels.data() : nullptr; }
        void Reset() { allocated=false; ++resets; }
    } storage;
    bool allowAllocate=true, allowAddress=true, allowFlush=true;
    unsigned allocations=0, validations=0, flushes=0;
    const auto prepare=[&] {
        return m::EnsureImages(storage,[&] {
            ++allocations;
            storage.allocated=allowAllocate;
            return allowAllocate;
        },[&](const void *data,unsigned bytes) {
            ++validations;
            assert(data==storage.pixels.data() && bytes==49152);
            return allowAddress;
        },[&](const void *data,unsigned bytes) {
            ++flushes;
            assert(data==storage.pixels.data() && bytes==m::ImageBytes);
            for (unsigned i=0;i<m::Extra.size();++i)
                for (unsigned j=0;j<m::IconPixels;++j)
                    assert(storage.pixels[i*m::IconPixels+j]==icons[i][j]);
            return allowFlush;
        });
    };
    assert(prepare()); // 初回表示で生成してから全範囲を書き戻す。
    assert(allocations==1 && validations==1 && flushes==1 && storage.resets==0);
    // 追加面へ移動して閉じ直した時、描画済みの不変画像を再利用する。
    pages.Begin(1);
    assert(pages.Turn(1) && pages.Id(0)==m::Extra[0]);
    assert(pages.Turn(1) && pages.Id(23)==m::Extra[23]);
    pages.Begin(pages.lastNormal);
    assert(pages.current==1 && prepare());
    assert(allocations==1 && validations==1 && flushes==1);
    storage.Reset(); // 未使用で閉じた時は返し、次の入場で用意し直す。
    allowAllocate=false;
    assert(!prepare() && !storage.Get() && storage.resets==1 && flushes==1);
    allowAllocate=true;
    allowAddress=false;
    assert(!prepare() && !storage.Get() && storage.resets==2 && flushes==1);
    allowAddress=true;
    allowFlush=false; // キャッシュ書き戻し不可なら純正のまま。画像は保持しない。
    assert(!prepare() && !storage.Get() && storage.resets==3 && flushes==2);
    allowFlush=true; // 次回の明示的ONで再試行可能。
    assert(prepare() && storage.Get() && storage.resets==3 && flushes==3);
    assert(allocations==5 && validations==4);
    std::puts("reaction book: 40 normal + 24 extra, page navigation, drag isolation, immutable unique icons, cache flush lifecycle OK");
}
