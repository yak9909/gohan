#include "game/reaction_book_model.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>

namespace m=gohan::game::reaction_book::detail;
// 実測の記録サイズ (0x60E0) が旧実容量 (0x6000) を越える例を、記録開始前の実装共通処理で再現。
struct RecordRig {
    static constexpr std::uintptr_t Old=0x327F4760, New=0x32700000;
    std::array<std::uint8_t,m::StockRecordBytes+m::QueueBytes> old{};
    std::array<std::uint8_t,m::ExpandedRecordBytes+m::QueueBytes+16> fresh{};
    m::Record state{0x327F4700,Old,Old+m::StockRecordBytes,37,m::StockRecordBytes,m::StockRecordBytes,
                    0x5F00,0,0x5F00,1,0,0,0,true};
    bool canAllocate=true, canAccess=true, changeOwner=false, changeAfterCopy=false;
    unsigned allocate=0, copied=0, committed=0, freeOld=0, freeNew=0;
    m::Record Observe() const { return state; }
    std::uintptr_t Allocate(unsigned n) {
        assert(n==m::ExpandedRecordBytes+m::QueueBytes);
        ++allocate;
        if (changeOwner) ++state.id;
        return canAllocate?New:0;
    }
    bool Writable(std::uintptr_t at,unsigned n) const { return canAccess && at==New && n==m::ExpandedRecordBytes+m::QueueBytes; }
    void Free(std::uintptr_t at) { if (at==Old) ++freeOld; else {assert(at==New); ++freeNew;} }
    void Copy(std::uintptr_t to,std::uintptr_t from,unsigned n) {
        assert(to>=New && to-New+n<=fresh.size()-16 && from>=Old && from-Old+n<=old.size());
        assert(!committed && !freeOld);
        std::memcpy(fresh.data()+to-New,old.data()+from-Old,n);
        ++copied;
        if (changeAfterCopy) ++state.id;
    }
    void Commit(const m::Record &r,std::uintptr_t addr) {
        assert(state==r && addr==New && copied==2);
        state.base=addr;state.queue=addr+m::ExpandedRecordBytes;
        state.capacity=state.layoutCapacity=m::ExpandedRecordBytes;
        ++committed;
    }
    bool RecordBothArrows(unsigned bytes) const {
        // 追加表示は拡張済みの実体のみ。事後検出でなく入口で抑止。
        return m::ValidRecord(state) && state.capacity==m::ExpandedRecordBytes &&
            state.base==New && bytes<=state.capacity;
    }
};
void TestRecord() {
    // 実測のLayout仮想表と原本を照合した固定フィクスチャ。本体アドレスとの混同を再発させない。
    static_assert(m::StockLayout(0x008F1F54,0x005686D0,0x005682DC));
    static_assert(!m::StockLayout(0x008F1F54,0x005686D4,0x005682DC));
    RecordRig r;
    for (unsigned i=0;i<r.old.size();++i) r.old[i]=std::uint8_t(i);
    r.fresh.fill(0xCD);
    assert(!r.RecordBothArrows(0x60E0));
    const auto stock=r.state;
    r.canAllocate=false;
    assert(!m::EnsureRecord(r) && r.state==stock && !r.freeOld && !r.freeNew && !r.committed);
    assert(!r.RecordBothArrows(0x60E0));
    r.canAllocate=true;r.canAccess=false;
    assert(!m::EnsureRecord(r) && r.state==stock && !r.freeOld && r.freeNew==1);
    r.canAccess=true;
    assert(m::EnsureRecord(r) && r.RecordBothArrows(0x60E0) && r.RecordBothArrows(2*m::StockRecordBytes));
    assert(!r.RecordBothArrows(m::ExpandedRecordBytes+1) && r.freeOld==1 && r.committed==1);
    assert(!std::memcmp(r.fresh.data(),r.old.data(),stock.used));
    assert(!std::memcmp(r.fresh.data()+m::ExpandedRecordBytes,r.old.data()+m::StockRecordBytes,m::QueueBytes));
    for (unsigned i=r.fresh.size()-16;i<r.fresh.size();++i) assert(r.fresh[i]==0xCD);
    // OFFと再Bindで同じ純正IDの本物の容量を保ち、追加確保も解放もしない。
    const unsigned calls=r.allocate;
    assert(m::EnsureRecord(r) && r.allocate==calls && r.freeOld==1);
    // 純正のID破棄は新領域だけを返す。次の帳は元の純正容量から始まる。
    r.Free(r.state.base);assert(r.freeOld==1 && r.freeNew==2);
    RecordRig again;
    assert(!again.RecordBothArrows(0x60E0) && m::EnsureRecord(again));
    for (unsigned i=0;i<6;++i) {
        RecordRig bad;
        switch(i) {
        case 0: bad.state.safe=false; break; // 選択中・管理欄不一致
        case 1: bad.state.queueUsed=1; break;
        case 2: bad.state.used=0x60E0; break; // 実ダンプの破壊済み状態は修理しない
        case 3: bad.state.queue+=4;break;
        case 4: bad.state.layoutCapacity=m::ExpandedRecordBytes; break; // 容量欄だけでは不許可
        case 5: bad.state.bytes=0x60E0;break;
        }
        const auto original=bad.state;
        assert(!m::EnsureRecord(bad) && !bad.allocate && bad.state==original && !bad.freeOld);
    }
    for (bool afterCopy:{false,true}) {
        RecordRig stale;stale.changeOwner=!afterCopy;stale.changeAfterCopy=afterCopy;
        assert(!m::EnsureRecord(stale) && !stale.committed && !stale.freeOld && stale.freeNew==1);
    }
    std::puts("reaction record: real 0x60e0 overflow prevented before draw, backing ownership/rollback OK");
}
int main() {
    TestRecord();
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
                // 純正の絵と同じく、絵の上の行を先に置く。
                const auto pixel=icons[i][m::Morton(x,y)];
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
