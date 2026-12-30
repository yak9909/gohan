#include "game/reaction_book.hpp"
#include "game/reaction_book_model.hpp"
#include "game/generated/api.hpp"
#include "game/heap.hpp"
#include "game/hook_batch.hpp"
#include "game/lyt/arc_layout.hpp"
#include "core/signal.hpp"
#include <CTRPluginFramework.hpp>
#include <CTRPluginFrameworkImpl/Graphics/OSDImpl.hpp>
#include <CTRPluginFrameworkImpl/System/ProcessImpl.hpp>
#include <3ds.h>
#include <array>
#include <cstring>
#include <new>

namespace gohan::game::reaction_book {
namespace {
using namespace generated;
using namespace detail;
using Address = std::uintptr_t;
constexpr Address Update = 0x0025F104, Wait = 0x0025D798, Execute = 0x0025DEBC, Dispose = 0x0025F4B8;
constexpr Address Refresh = 0x00320348, Chosen = 0x007229B0, Decided = 0x00722C34, CancelDrag = 0x0029B938;
constexpr Address CanReact = 0x005C328C, PlayReaction = 0x005C2968, HideName = 0x0031DE04;
constexpr Address TurnState = 0x0025D5D4, DecideAnim = 0x002F6694, Room = 0x002F75CC;
constexpr Address MenuManager = 0x00949D4C, MenuFlags = 0x00949D68, OwnSave = 0x00AA914C, OwnSlot = 0x00AA7990;
constexpr Address BookTable = 0x008E926C, IconTable = 0x008EEC4C, NativeReactions = 0x00889550;
constexpr unsigned ObjectBytes = 32300, ControlOffset = 28204, LayoutOffset = 660, IconOffset = 1196, IconStride = 644;
constexpr unsigned ArrowOffset = 26956, ArrowStride = 304, DragGroup = 27564, NameOffset = 28484;
constexpr unsigned Left = 32268, Locked = 32269, Closing = 32272, Clicked = 32273, ReactAllowed = 32276;
constexpr unsigned Special = 32277, LastSelect = 32288, LastName = 32292, Setup = 32296;
constexpr unsigned CurrentState = 52, DragActive = 248, ControlFlags = 212, Source = 180, Target = 260;
constexpr unsigned NodeIndex = 200, NodeEnabled = 217, DragEnabled = 317;
constexpr unsigned ImageReserve = 0x10000, TextureFormat = 8; // BCLIM RGBA4
core::Signal wired, enabled, stopping;
core::ActivityCount active;
struct Scope {
    Scope() { active.Enter(); }
    ~Scope() { active.Leave(); }
};
template<class R,class... A> R Call(Address function,A... args) {
    return reinterpret_cast<R(*)(A...)>(function)(args...);
}
bool Area(Address address,std::size_t bytes,unsigned permissions=MEMPERM_READ) {
    if (!address || !bytes || address+bytes < address) return false;
    MemInfo mem{}; PageInfo page{};
    return svcQueryMemory(&mem,&page,address)>=0 && mem.state!=MEMSTATE_FREE &&
        (mem.perm & permissions)==permissions && address>=mem.base_addr &&
        address-mem.base_addr<mem.size && bytes<=mem.size-(address-mem.base_addr);
}
template<class T> T Read(Address addr) {
    T result{};
    if (Area(addr,sizeof(T))) std::memcpy(&result,reinterpret_cast<const void*>(addr),sizeof(T));
    return result;
}
template<class T> T &Field(Address addr) { return *reinterpret_cast<T*>(addr); }
bool LiveBook(Address self) {
    return Area(self,ObjectBytes,MEMPERM_READ|MEMPERM_WRITE) && Read<Address>(self)==BookTable &&
        Field<unsigned>(self+Setup)>=4 && Field<std::uint8_t>(self+Special)==0;
}
bool ValidBook(Address self) {
    const auto mgr=Read<Address>(MenuManager);
    return Area(mgr,0x1F4) && Read<Address>(mgr+0x1F0)==self && LiveBook(self);
}
Address Node(Address self,unsigned index) { return self+IconOffset+IconStride*index; }
Address Arrow(Address self,unsigned index) { return self+ArrowOffset+ArrowStride*index; }
unsigned Physical(Address self) { return Field<std::uint8_t>(self+Left) ? 0u : 1u; }
bool InWait(Address self) { return Field<Address>(self+CurrentState)==Wait; }
bool IsClosing(Address self) { return Field<std::uint8_t>(self+Closing)!=0 || (Read<unsigned>(MenuFlags)&0x20u)!=0; }

// 数字の絵は一度生成し、描画から参照されている間は一切上書きしない。
alignas(heap::TailBlock) std::byte imageStorage[sizeof(heap::TailBlock)];
heap::TailBlock *images=nullptr;
bool renderedImages=false;
bool ImagesReady() {
    if (!images) images=new (imageStorage) heap::TailBlock;
    return EnsureImages(*images, [] {
        return heap::Measure(heap::Kind::Resource,128).Allows(ImageBytes+ImageReserve,ImageBytes) &&
            images->Allocate(heap::Kind::Resource,ImageBytes,128);
    }, [](const void *pixels, unsigned bytes) {
        const auto at=reinterpret_cast<Address>(pixels);
        return at>=0x30000000 && at<=0x40000000-bytes && Area(at,bytes,MEMPERM_WRITE);
    }, [](void *pixels, unsigned bytes) {
        // プラグイン側のGSPサービスハンドルに頼らず、既存のレイアウト描画と同じ
        // 現在プロセスのキャッシュ書き戻しを使う。失敗時は画像を公開しない。
        return R_SUCCEEDED(svcFlushProcessDataCache(CUR_PROCESS_HANDLE,
                                                   reinterpret_cast<Address>(pixels),bytes));
    });
}
// 純正GPUリストの管理欄。記録の変更はゲームの更新内、対象が現在選択・実行されていない時のみ。
// 純正のAllocateListStorageは旧領域を先に解放し、失敗でも新領域を使うので呼ばない。
constexpr Address GpuManager=0x00AD98C0, GpuAllocator=0x0096EAA4, GpuAllocate=0x00120A18, GpuFree=0x001209E0;
constexpr Address AllocatorTable=0x00904FA4;
Address FindRecord(unsigned id) {
    if (!id) return 0;
    auto at=Read<Address>(GpuManager+28+4*(id&31u));
    for (unsigned i=0; at && i<256; ++i) {
        if (!Area(at,68,MEMPERM_READ|MEMPERM_WRITE)) return 0;
        const auto found=Field<unsigned>(at);
        if (found==id) return at;
        if (found>id || (found&31u)!=(id&31u)) return 0;
        at=Field<Address>(at+64);
    }
    return 0;
}
struct RecordPort {
    SsysMaLayoutNode &layout;
    Record Observe() const {
        Record r;
        r.id=layout.command_list_id; r.list=FindRecord(r.id);
        if (!r.list || !Area(GpuManager+156,8) || r.list==Read<Address>(GpuManager+156) ||
            r.list==Read<Address>(GpuManager+160) || !Area(reinterpret_cast<Address>(layout.vptr),sizeof(*layout.vptr)) ||
            !StockLayout(reinterpret_cast<Address>(layout.vptr),reinterpret_cast<Address>(layout.vptr->record_pane_tree),
                         reinterpret_cast<Address>(layout.vptr->replay_recorded_list)) ||
            layout.replay_option!=1) return r;
        const auto a=r.list;
        r.base=Field<Address>(a+4); r.capacity=Field<unsigned>(a+8); r.used=Field<unsigned>(a+12);
        r.queue=Field<Address>(a+24); r.queueCapacity=Field<unsigned>(a+28); r.queueUsed=Field<unsigned>(a+32);
        r.layoutCapacity=layout.command_capacity_bytes; r.offset=layout.record_offset; r.bytes=layout.record_bytes;
        r.gxOffset=layout.record_gx_offset; r.gxCount=layout.record_gx_count;
        r.safe=(r.capacity==StockRecordBytes || r.capacity==ExpandedRecordBytes) &&
            Area(r.base,r.capacity+QueueBytes,MEMPERM_READ|MEMPERM_WRITE) &&
            !Field<unsigned>(a+16) && !Field<unsigned>(a+20) && !Field<unsigned>(a+36) &&
            !Field<unsigned>(a+40) && !Field<unsigned>(a+48) && !Field<unsigned>(a+52);
        return r;
    }
    Address Allocate(unsigned bytes) const {
        const auto owner=Read<Address>(g_GraphicMemoryMgr_addr);
        if (!Area(owner,32) || Field<Address>(owner)!=AllocatorTable ||
            Read<Address>(GpuAllocator)!=GpuAllocate || Read<Address>(GpuAllocator+4)!=GpuFree ||
            !heap::Measure(heap::Kind::Command,16).Allows(bytes+0x10000u,bytes)) return 0;
        return Call<Address>(GpuAllocate,0x10000u,0x105u,layout.command_list_id,bytes);
    }
    void Free(Address at) const { Call<void>(GpuFree,0x10000u,0x105u,layout.command_list_id,at); }
    bool Writable(Address at,unsigned bytes) const { return Area(at,bytes,MEMPERM_READ|MEMPERM_WRITE); }
    void Copy(Address to,Address from,unsigned bytes) const {
        if (bytes) std::memcpy(reinterpret_cast<void*>(to),reinterpret_cast<const void*>(from),bytes);
    }
    void Commit(const Record &before,Address fresh) {
        // 未選択の純正IDだけに先行取得した領域を移す。再生はCPUが現在リストへ転写する。
        Field<Address>(before.list+4)=fresh;
        Field<unsigned>(before.list+8)=ExpandedRecordBytes;
        Field<Address>(before.list+24)=fresh+ExpandedRecordBytes;
        layout.command_capacity_bytes=ExpandedRecordBytes;
        layout.record_dirty=1;
    }
};
RecordPort BookRecord(Address self) { return {*reinterpret_cast<SsysMaLayoutNode*>(self+LayoutOffset)}; }
struct Texture {
    NwLytPicture *pic=nullptr;
    NwLytTexMap *map=nullptr;
    alignas(8) NwLytTexMap stock{};
    std::uint8_t flags=0;
    bool saved=false;
    bool Bind(Address node,const char *name) {
        pic=Call<NwLytPicture*>(SsysMaLayoutNode_FindPicture_addr,
            reinterpret_cast<SsysMaLayoutNode*>(node+304),name);
        if (!Area(reinterpret_cast<Address>(pic),sizeof(*pic))) return false;
        const auto mat=pic->material;
        if (!Area(reinterpret_cast<Address>(mat),sizeof(*mat),MEMPERM_READ|MEMPERM_WRITE) ||
            !(mat->count_bits & NwLytMaterialCountMask_TexMaps)) return false;
        map=mat->variable_data;
        return Area(reinterpret_cast<Address>(map),sizeof(*map),MEMPERM_READ|MEMPERM_WRITE);
    }
    bool Live() const {
        return pic && map && Area(reinterpret_cast<Address>(pic),sizeof(*pic)) &&
            Area(reinterpret_cast<Address>(pic->material),sizeof(NwLytMaterial),MEMPERM_READ|MEMPERM_WRITE) &&
            pic->material->variable_data==map && Area(reinterpret_cast<Address>(map),sizeof(*map),MEMPERM_READ|MEMPERM_WRITE);
    }
    bool Paint(unsigned i) {
        // Bind時に検査済みの同じ一冊の素材。通常の毎フレームは参照元だけ照合する。
        if (!pic || !map || !pic->material || pic->material->variable_data!=map || i>=Extra.size()) return false;
        if (!saved) { stock=*map; flags=pic->material->flags; saved=true; }
        const auto *pixels=static_cast<const std::uint16_t*>(images->Get())+i*IconPixels;
        const auto physical=unsigned(reinterpret_cast<Address>(pixels)-0x10000000u);
        if (map->texture_address==physical && map->image_width==IconSide && map->image_height==IconSide &&
            (map->sampler_bits&0xF00u)==(TextureFormat<<8)) return true;
        const bool set=lyt::SetTexture(pic,pixels,IconSide,TextureFormat);
        renderedImages |= set;
        return set;
    }
    void Restore() {
        if (saved && Live()) { *map=stock; pic->material->flags=flags & ~4u; }
        saved=false;
    }
};
struct Cell {
    std::array<Texture,2> tex;
    NwLytPane *root=nullptr;
    bool hidden=false;
    bool Bind(Address node) {
        if (Field<Address>(node)!=IconTable || Field<unsigned>(node+NodeIndex)>=40) return false;
        const auto layout=Field<Address>(node+28);
        if (!Area(layout,36)) return false;
        root=Read<NwLytPane*>(layout+32);
        return Area(reinterpret_cast<Address>(root),sizeof(*root),MEMPERM_READ|MEMPERM_WRITE) &&
            tex[0].Bind(node,"P_btn") && tex[1].Bind(node,"P_btn_sh");
    }
    bool Paint(Address node,unsigned page,unsigned slot,bool allow) {
        const unsigned index=ExtraIndex(page,slot);
        hidden=true;
        const bool present=index<Extra.size();
        if (present && (!tex[0].Paint(index)||!tex[1].Paint(index))) return false;
        if (!root || !Field<Address>(node+28) || Field<Address>(Field<Address>(node+28)+32)!=reinterpret_cast<Address>(root)) return false;
        root->flags=std::uint8_t((root->flags & ~1u) | unsigned(present));
        Field<std::uint8_t>(node+NodeEnabled)=std::uint8_t(present && allow);
        return true;
    }
    void Restore(Address node,bool refresh) {
        if (!hidden) return;
        for (auto &t:tex) t.Restore();
        if (refresh) Call<void>(Refresh,node); // 習得状態が変化していても現在値で描き直す。
        else {
            // フレームが止まった終了境界ではゲームの描画関数を呼ばない。閉じるまで入力も通さない。
            if (Area(reinterpret_cast<Address>(root),sizeof(*root),MEMPERM_WRITE)) root->flags &= ~1u;
            Field<std::uint8_t>(node+NodeEnabled)=0;
        }
        hidden=false;
    }
};
// 純正の追加矢印1組は画面部品6個（絵4、通常1、当たり判定1）。
// 未知の描画種類や追加の子があれば、純正記録予算を根拠にできないため拒否する。
bool ArrowTree(NwLytPane *pane,unsigned &nodes,unsigned &pictures,unsigned &plain,unsigned &bounds) {
    if (!Area(reinterpret_cast<Address>(pane),sizeof(*pane)) || ++nodes>6) return false;
    switch (reinterpret_cast<Address>(pane->vptr)) {
    case 0x008FBFFC: ++pictures; break;
    case 0x008FBE7C: ++plain; break;
    case 0x008FC104: ++bounds; break;
    default: return false;
    }
    auto *const end=&pane->children;
    for (auto *link=end->next;link!=end;) {
        const auto at=reinterpret_cast<Address>(link);
        if (at<offsetof(NwLytPane,sibling_link) || !Area(at,sizeof(*link))) return false;
        auto *child=reinterpret_cast<NwLytPane*>(at-offsetof(NwLytPane,sibling_link));
        if (!Area(reinterpret_cast<Address>(child),sizeof(*child)) || child->parent!=pane ||
            !ArrowTree(child,nodes,pictures,plain,bounds)) return false;
        link=link->next;
    }
    return true;
}
struct Nav {
    NwLytPane *pane=nullptr;
    float x=0;
    std::uint8_t alpha=0, flags=0, node=0, alternate=0;
    bool saved=false;
    bool Bind(Address self,const char *name) {
        pane=Call<NwLytPane*>(SsysMaLayoutNode_FindPane_addr,
            reinterpret_cast<SsysMaLayoutNode*>(self+LayoutOffset),name);
        unsigned nodes=0,pictures=0,plain=0,bounds=0;
        return Area(reinterpret_cast<Address>(pane),sizeof(*pane),MEMPERM_READ|MEMPERM_WRITE) &&
            ArrowTree(pane,nodes,pictures,plain,bounds) && nodes==6 && pictures==4 && plain==1 && bounds==1;
    }
    bool Show(Address arrow,float position) {
        if (!Area(reinterpret_cast<Address>(pane),sizeof(*pane),MEMPERM_READ|MEMPERM_WRITE)) return false;
        if (!saved) {
            x=pane->translate[0]; alpha=pane->alpha; flags=pane->flags;
            node=Field<std::uint8_t>(arrow+NodeEnabled);
            alternate=Field<std::uint8_t>(arrow+301); saved=true;
        }
        pane->translate[0]=position; pane->alpha=255; pane->flags|=1u;
        Field<std::uint8_t>(arrow+NodeEnabled)=1;
        Field<std::uint8_t>(arrow+301)=1;
        return true;
    }
    void Restore(Address arrow) {
        if (!saved) return;
        if (Area(reinterpret_cast<Address>(pane),sizeof(*pane),MEMPERM_WRITE)) {
            pane->translate[0]=x; pane->alpha=alpha; pane->flags=flags;
        }
        Field<std::uint8_t>(arrow+NodeEnabled)=node;
        Field<std::uint8_t>(arrow+301)=alternate;
        saved=false;
    }
};
struct Session {
    Address self=0, save=0;
    unsigned slot=4;
    Pages pages;
    std::array<Cell,40> cells;
    std::array<Nav,2> nav;
    std::uint8_t drag=0;
    bool dragSaved=false, retiring=false;
    bool Same(Address book) const { return self==book && self && ValidBook(self); }
    bool Own(Address book) const { return Same(book) && save && Read<Address>(OwnSave)==save && slot<4 && Read<std::uint8_t>(OwnSlot)==slot; }
    bool Live(Address book) const { return self==book && self && LiveBook(self); }
    void Clear() {
        self=save=0; slot=4; pages.Begin(0);
        for (auto &cell:cells) cell={};
        for (auto &arrow:nav) arrow={};
        drag=0; dragSaved=retiring=false;
    }
    bool Bind(Address book) {
        if (!ValidBook(book) || !Read<Address>(OwnSave) || !Area(OwnSlot,1) || Read<std::uint8_t>(OwnSlot)>=4 || Call<unsigned>(Room)==164 || !ImagesReady()) return false;
        // キャッシュする先は、この一冊の構築済み純正レイアウトだけ。
        for (unsigned i=0;i<cells.size();++i)
            if (Field<unsigned>(Node(book,i)+NodeIndex)!=i || !cells[i].Bind(Node(book,i))) { Clear(); return false; }
        if (!nav[0].Bind(book,"N_btn_L")||!nav[1].Bind(book,"N_btn_R")) { Clear(); return false; }
        auto record=BookRecord(book);
        if (!EnsureRecord(record)) { Clear(); return false; } // 追加paneを可視にするより先
        // 増設済みリストはOFFでも純正所有のまま。次のBindで同じ領域を再利用し純正破棄に任せる。
        self=book; save=Read<Address>(OwnSave); slot=Read<std::uint8_t>(OwnSlot); pages.Begin(Physical(book));
        return true;
    }
    void RestoreNavigation() {
        for (unsigned i=0;i<2;++i) nav[i].Restore(Arrow(self,i));
    }
    void RestoreDrag() {
        if (!dragSaved) return;
        Field<std::uint8_t>(self+DragGroup+DragEnabled)=drag;
        dragSaved=false;
    }
    void Restore(bool refresh) {
        RestoreNavigation(); RestoreDrag();
        for (unsigned i=0;i<cells.size();++i) cells[i].Restore(Node(self,i),refresh);
    }
    void KeepNormalPage() {
        // 本人切替があった場合も、純正の終了時ページ印を新しい本人の値から外さない。
        const auto now=Read<Address>(OwnSave);
        if (now==save && Read<std::uint8_t>(OwnSlot)==slot)
            Field<std::uint8_t>(self+Left)=std::uint8_t(pages.lastNormal==0);
        else if (now && Area(now+35320,1))
            Field<std::uint8_t>(self+Left)=std::uint8_t(Read<std::uint8_t>(now+35320)!=0);
    }
    void Retire(bool refresh) {
        // 非公開ページと通常ページの間の移行中でも、純正閉じる経路以外には進まない。
        if (pages.Hidden() || Physical(self)!=pages.lastNormal ||
            pages.side[0]>=2 || pages.side[1]>=2) {
            retiring=true;
            Field<std::uint8_t>(self+Closing)=1;
        }
        Restore(refresh);
    }
    bool Paint() {
        // 純正側が別の記録先に替えた場合も予算未確保で追加paneを出さない。
        const auto r=BookRecord(self).Observe();
        if (!ValidRecord(r) || r.capacity!=ExpandedRecordBytes) return false;
        const bool allow=Field<std::uint8_t>(self+ReactAllowed)!=0;
        const bool waiting=InWait(self);
        if (waiting) pages.Settled();
        for (unsigned i=0;i<cells.size();++i) {
            const auto page=pages.side[i/Slots];
            if (page<2) cells[i].Restore(Node(self,i),true);
            else if (!cells[i].Paint(Node(self,i),page,i%Slots,allow)) return false;
        }
        if (pages.Hidden()) {
            auto &canDrag=Field<std::uint8_t>(self+DragGroup+DragEnabled);
            if (!dragSaved) { dragSaved=true; drag=canDrag; }
            canDrag=0;
        } else if (waiting) RestoreDrag();
        // 純正は物理側と反対向きの矢印だけを出す。追加ページが存在する時だけ、もう一方を有効にする。
        if (waiting) {
            const bool dragging=Field<std::uint8_t>(self+ControlOffset+DragActive)!=0;
            const unsigned extra=Physical(self);
            const int direction=extra ? 1 : -1;
            if (pages.CanTurn(direction,dragging) && !nav[extra].Show(Arrow(self,extra),extra?163.f:-163.f)) return false;
            if (!pages.CanTurn(direction,dragging)) nav[extra].Restore(Arrow(self,extra));
        }
        return true;
    }
};
Session session;
int NativeUpdate(Address self) {
    return CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<int>(self);
}
int NativeWait(Address self) {
    return CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<int>(self);
}
__attribute__((noinline)) int OnUpdate(Address self) {
    Scope scope;
    if (session.self && !session.Live(session.self)) session.Clear();
    if (session.Same(self) && (!enabled.Get() || stopping.Get() || !session.Own(self) || IsClosing(self))) {
        // 閉じる最中も最後の通常ページの情報だけ保持する。
        session.Retire(true);
        if (!session.retiring) session.Clear();
        if (!enabled.Get() && images && !renderedImages) images->Reset();
    }
    const int result=NativeUpdate(self);
    if (!ValidBook(self)) return result;
    if (!session.self && enabled.Get() && !stopping.Get() && !IsClosing(self) && InWait(self)) {
        if (!session.Bind(self)) {
            enabled.Set(false); // 不成立を再試行し続けない。メニューにもOFFが返る。
            if (images && !renderedImages) images->Reset();
        }
    }
    if (session.Own(self) && enabled.Get() && !stopping.Get() && !IsClosing(self) && !session.retiring) {
        if (!session.Paint()) { enabled.Set(false); session.Retire(true); }
    }
    return result;
}
// 通常の入力処理そのものを呼ぶ。ページ矢印だけ論理順に読み替え、反応実行は別の入口で選択IDを渡す。
__attribute__((noinline)) int OnWait(Address self) {
    Scope scope;
    if (!session.Same(self)) return NativeWait(self);
    if (session.retiring || !session.Own(self) || !enabled.Get() || stopping.Get() || IsClosing(self)) {
        if (session.pages.Hidden()) Field<std::uint8_t>(self+Closing)=1;
        return NativeWait(self);
    }
    const auto control=self+ControlOffset;
    const bool hidden=session.pages.Hidden();
    const bool dragging=Field<std::uint8_t>(control+DragActive)!=0;
    // 追加枠は並べ替えできない。純正の取消で端点・決定・つかむアニメを片付ける。
    const auto target=Field<Address>(control+Target);
    if (hidden && (dragging || target)) Call<void>(CancelDrag,control);
    else if (dragging && target) {
        const int targetIndex=Read<int>(target+NodeIndex);
        if ((targetIndex==40 || targetIndex==41) && !session.pages.CanTurn(targetIndex==40?-1:1,true))
            Call<void>(CancelDrag,control);
    }
    const unsigned before=Physical(self);
    const auto state=Field<Address>(control+184);
    const bool arrowDecision=(Field<unsigned>(control+ControlFlags)&2u) &&
        state==DecideAnim && !Field<unsigned>(control+188) &&
        !Call<bool>(Decided,control) && !Field<Address>(control+Target);
    const int index=arrowDecision ? Call<int>(Chosen,control) : -1;
    int direction=0;
    Address swapped=0;
    unsigned originalIndex=0;
    if (index==40 || index==41) {
        direction=index==40 ? -1 : 1;
        if (!session.pages.CanTurn(direction,dragging)) {
            Call<void>(CancelDrag,control);
            direction=0;
        } else {
            swapped=Arrow(self,unsigned(index-40))+NodeIndex;
            originalIndex=Field<unsigned>(swapped);
            // 物理面は毎回反転する。純正はその番号で対応するスライドを選ぶ。
            Field<unsigned>(swapped)=before==0 ? 41u : 40u;
        }
    }
    if (hidden) {
        // 非公開枠には純正の名称がない。通常の名前を誤って見せない。
        if (Field<std::uint8_t>(self+29744)) Call<void>(HideName,self+NameOffset);
        Field<int>(self+LastSelect)=-1; Field<int>(self+LastName)=-1;
    }
    const bool turnedByArrow=swapped!=0;
    // 入力待ちの名前表示だけがこの欄を読む。実行ゲートは純正関数 CanReact で確認する。
    const auto allow=Field<std::uint8_t>(self+ReactAllowed);
    if (hidden) Field<std::uint8_t>(self+ReactAllowed)=0;
    const int result=NativeWait(self);
    if (!session.Live(self)) return result;
    if (hidden) Field<std::uint8_t>(self+ReactAllowed)=allow;
    if (swapped) Field<unsigned>(swapped)=originalIndex;
    if (Physical(self)!=before && Field<Address>(self+CurrentState)==TurnState) {
        // もう一方の物理面の描画を、このフレームの描画登録より前に準備する。
        if (!turnedByArrow) direction=before==0 ? 1 : -1; // 通常のドラッグでのページ移動
        // 遷移の開始は純正アニメが矢印を更新済み。古い見た目を戻さない。
        for (auto &n:session.nav) n.saved=false;
        if (!session.pages.Turn(direction,!turnedByArrow)) session.Retire(true);
    }
    return result;
}
__attribute__((noinline)) int OnExecute(Address self,int index) {
    Scope scope;
    if (!session.Live(self) || !session.pages.Hidden())
        return CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<int>(self,index);
    const auto id=index>=0 ? session.pages.Id(unsigned(index)) : 0;
    if (!id || session.retiring || !session.Own(self) || !enabled.Get() || stopping.Get() || IsClosing(self) ||
        !Call<unsigned>(CanReact)) return 0;
    // 純正と同じ本人用要求。保存されたリアクションIDには触れない。
    Field<unsigned>(MenuFlags)|=0x400u;
    return Call<int>(PlayReaction,int(id),1,0,0,0);
}
__attribute__((noinline)) int OnDispose(Address self) {
    Scope scope;
    if (session.Live(self)) {
        session.Restore(false);
        // 追加ページの物理位置を保存のページ印に残さない。
        session.KeepNormalPage();
        session.Clear();
        if (images && !renderedImages) images->Reset();
    }
    return CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<int>(self);
}
const HookSpec hooks[]={
    {{Update,32,0xF82F16B3},reinterpret_cast<Address>(OnUpdate),HookKind::Mitm},
    {{Wait,32,0x4D140F76},reinterpret_cast<Address>(OnWait),HookKind::Mitm},
    {{Execute,32,0xE8D119E5},reinterpret_cast<Address>(OnExecute),HookKind::Mitm},
    {{Dispose,32,0xD7BF706C},reinterpret_cast<Address>(OnDispose),HookKind::Mitm}
};
const CodeCheck checks[]={
    {Refresh,32,0x124B59B8},{Chosen,32,0x13F8A852},{Decided,32,0xA618B24B},
    {CancelDrag,32,0x4B9839FF},{CanReact,32,0xD1BDDA0B},{PlayReaction,32,0xAF0F2617},
    {SsysMaLayoutNode_FindPane_addr,32,0x4B043E36},{SsysMaLayoutNode_FindPicture_addr,32,0xE0EA427B},{nwlyt_TexMap_UpdateGpuRegs_addr,32,0x421D6C6D},
    {HideName,32,0xD08C7369},{DecideAnim,32,0xFE1D5120},{TurnState,32,0xA60FEEEA},
    {Room,32,0xD9B97DB2},{NativeReactions,32,0xD2E12CF8},{BookTable,32,0x5BFB6B38},{IconTable,32,0xAB809ECB},
    {GpuAllocate,52,0xAA9C6897},{GpuFree,52,0x7EAD2410},{0x006165A8,156,0xB08FA28F},{0x00616510,92,0x47F1DAF1},
    {AllocatorTable,24,0x047F485B},{0x001216BC,32,0x885281CD},{0x00121988,32,0x342CDC29},{0x00127D98,32,0x08B88653},
    {0x0025E728,16,0xD2FBBCCA},{0x005685A4,32,0xBB11D23E},{0x005686D0,36,0xEBF07E67},{0x007B0A28,32,0x59D3D523},
    {0x008F1F54,28,0x99B105F2},{0x005682DC,32,0x1962E3D5},
    {0x0055D818,32,0x88D85A7D},{0x0055D424,32,0xC8D959BF}
};
HookBatch batch(NativeHookBackend(),hooks);
} // namespace

bool Wire() {
    if (wired.Get()) return true;
    enabled.Set(false); stopping.Set(false);
    if (!VerifyNative(checks) || !Area(NativeReactions,Normal.size()) ||
        std::memcmp(reinterpret_cast<const void*>(NativeReactions),Normal.data(),Normal.size())!=0 ||
        batch.Wire()!=Result::Ok) return false;
    wired.Set();
    return true;
}
bool SetEnabled(bool on) {
    if (on && (!wired.Get() || stopping.Get())) return false;
    enabled.Set(on);
    return true;
}
bool Enabled() { return enabled.Get(); }
void StopForExit() { stopping.Set(); enabled.Set(false); }
void Shutdown() {
    StopForExit();
    if (!wired.Get()) return;
    // 画面停止の同期を待つ Pause は、フレームが停止していると戻らないことがある。
    // ゲームスレッドの停止だけを使い、処理中なら起こして有限回の猶予を与える。
    using namespace CTRPluginFramework;
    for (unsigned attempt=0;attempt<100;++attempt) {
        const bool own=!OSDImpl::IsFramePaused;
        if (own) ProcessImpl::LockGameThreads();
        const bool quiet=active.Get()==0;
        if (quiet || !own || attempt==99) {
            if (session.self && session.Live(session.self)) {
                session.Retire(false);
                if (session.retiring) session.KeepNormalPage();
            }
            session.Clear();
            batch.ShutdownStopped();
            wired.Set(false);
            // GPUの参照がすべて終わったことを確認できない停止経路では返さない。
            // 画像を描いていなければ即座に返せる。使用済み不変画像はゲームの終了まで保持する。
            if (images && quiet && !renderedImages) images->Reset();
            if (own && !OSDImpl::IsFramePaused) ProcessImpl::UnlockGameThreads();
            return;
        }
        ProcessImpl::UnlockGameThreads();
        svcSleepThread(1000000);
    }
}
}
