#include "game/map_collapse.hpp"
#include "game/map_collapse_model.hpp"
#include "game/map_players.hpp"
#include "game/bottom_screen.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/lyt/resource_api.hpp"
#include "game/lyt/top_overlay.hpp"
#include "core/mailbox.hpp"
#include "core/signal.hpp"
#include <CTRPluginFramework.hpp>
#include <array>
#include <cmath>
#include <cstring>

namespace gohan::game::map_collapse {
namespace {
using namespace generated;
using Address=std::uintptr_t;
using Layout=SsysMaLayoutNode;
constexpr Address ReplayAddr=ssys_ma_lyt_Layout_ReplayRecordedList_addr;
constexpr Address RecordAddr=ssys_ma_lyt_Layout_RecordPaneTree_addr;
// 仮想表は NOP を含む入口を指し、生成済みの関数名は直後の本体を指す。
constexpr Address RecordVirtualAddr=0x005686D0;
constexpr Address GpuLists=0x00AD98C0;
constexpr Address ViewportAddr=0x005692DC;
constexpr Address Screens=vc_MAPBOOL_addr+4, Manager=vc_MAPBOOL_addr+0x1C;
constexpr Address MapPart=0x008E82AC;
constexpr unsigned PartAt[]={2684,972,972,972,3508,1812};
// 地図を利用する純正マネージャも種類ごとにこの準備完了の印を調べる。
constexpr unsigned ReadyAt[]={1413,48119,50842,47034,61402,53018};
constexpr unsigned PartBytes=46060, PaneAt=45900, LayoutAt=45812, RangeAt=45972;
constexpr unsigned HolderBase=4, HolderStride=788, HolderNode=264, HolderCount=58, OwnHolder=44132;
constexpr int BottomDisplay=0x401, LeftEye=0x400, RightEye=0x410;
constexpr CodeCheck Checks[]={{RecordAddr,32,0xD2D7F049},{ViewportAddr,32,0x228BDA98},
    {GpuCmd_GetProperty_addr,32,0xF0AD58AF},{0x00222BC8,32,0xF4100EF2},{0x00220350,32,0x8CABD0F8},
    {0x0060DA4C,32,0xF7FD8183},{0x004B8C34,32,0x745E78D5},
    {0x006D0790,32,0xB3BCAF65},{0x006D0928,32,0x5272342E},{0x00568410,32,0x809B99EF},
    {RecordVirtualAddr,32,0xE2DD9FE1},{0x001216BC,32,0x885281CD},{0x007B0A28,32,0x59D3D523}};
core::Signal wired, enabled, allowed, touch_reserved, shifted, mini_ready;
Eyes eyes; // 描画スレッドだけが操作する。
core::Mailbox<Context> context_box;
core::Mailbox<MotionState> motion_box;
Gesture gesture; // 入力のフックだけが操作する。
#ifdef GOHAN_DEV
} // namespace
// 停止ダンプでシンボルから読める領域。三者それぞれ専用の書き手だけが更新する。
// 最終失敗の理由と値は成功後にも残す。
struct RefreshDebug { unsigned stage=0,epoch=0,identity=0,room=0; };
struct TouchDebug { unsigned flags=0,xy=0,epoch=0,shift=0; };
struct DrawDebug { unsigned stage=0,failures=0,successes=0,attempts=0,delta=0,eye=0,detail=0,need=0,free=0,
    list=0,gx=0,queue_count=0,queue_capacity=0,consecutive_left=0,consecutive_right=0; };
[[gnu::used]] RefreshDebug map_refresh_debug;
[[gnu::used]] TouchDebug map_touch_debug;
[[gnu::used]] DrawDebug map_draw_debug;
namespace {
#define DEV_ONLY(...) do { __VA_ARGS__; } while(false)
#else
#define DEV_ONLY(...) do {} while(false)
#endif

bool Readable(Address p,std::size_t n){return p && memory::Readable(p,n);}
template<class T> T At(Address p){T out{};std::memcpy(&out,reinterpret_cast<const void*>(p),sizeof out);return out;}
bool IsNode(const Map &map,const Layout *node) {
    if (!map.part || !node) return false;
    if(node==map.layout)return true;
    const Address at=reinterpret_cast<Address>(node),first=map.part+HolderBase+HolderNode;
    if(at<first)return false;
    const auto delta=at-first;
    return delta%HolderStride==0 && delta/HolderStride<HolderCount;
}
void ReplayPeers(const Map &map,const Layout *original,const Layout &drawing) {
    if(!map.part)return;
    if((map.kind==0 || map.kind==2) && reinterpret_cast<Address>(original)==map.part+OwnHolder+HolderNode)
        map_players::Replay(map.part,drawing);
    else if(map.kind!=0 && map.kind!=2 && original==map.layout) map_players::ReplayMap(map.part,drawing);
}
Context CurrentContext(Map m) {
    Context c{};
    if(!m.part || !m.pane || m.kind==2)return c;
    const unsigned room=At<g_CurrentRoomId_t>(g_CurrentRoomId_addr);
    if (!(room<2 || (room>=0x68 && room<0x80)))return c;
    const auto *range=reinterpret_cast<const float *>(m.part+RangeAt);
    float x=0,y=0;
    auto *pane=m.pane;
    for(unsigned depth=0;pane && depth<8;++depth){
        if(!Readable(reinterpret_cast<Address>(pane),sizeof(*pane)))return {};
        x+=pane->translate[0];y+=pane->translate[1];pane=pane->parent;
    }
    const float l=160+x+range[0]-range[2],r=160+x+range[0]+range[2];
    const float t=120-y-range[1]-range[3],b=120-y-range[1]+range[3];
    if(!std::isfinite(l)||!std::isfinite(r)||!std::isfinite(t)||!std::isfinite(b)||l< -320 || r>640 || t< -240 || b>480)return {};
    c={m.part,room,{std::max(0,int(std::floor(l))),std::max(0,int(std::floor(t))),
        std::min(320,int(std::ceil(r))),std::min(240,int(std::ceil(b)))}};
    return Valid(c.box)?c:Context{};
}
MotionState ReadMotion() {
    // 描画側には書込側のGestureを渡さず、固定長の値だけを受取る。
    static MotionState value{};static std::uint32_t generation=0;
    motion_box.ReadIfNew(value,generation);
    return value;
}
int Shift(const Map &m,Context &c) {
    if(!enabled.Get() || !allowed.Get())return 0;
    c=CurrentContext(m);
    static Context current{};static std::uint32_t generation=0;
    if(context_box.ReadIfNew(current,generation)==core::MailRead::Busy)return 0;
    const auto s=ReadMotion();
    return MatchingShift(c,current,s);
}
// 純正リスト選択と再生は id&31 の鎖を辿る。無いidを選択して新規作成させない。
bool SourceList(const Layout &node,GpuList &out) {
    if(!node.command_list_id)return false;
    auto ptr=At<Address>(GpuLists+28+4*(node.command_list_id&31u));
    for(unsigned i=0;ptr && i<128;++i) {
        if(!Readable(ptr,68))return false;
        const auto list=At<GpuList>(ptr);
        if(list.id==node.command_list_id) {
            if(!list.Valid() || list.capacity!=node.command_capacity_bytes ||
                !Readable(list.base,list.capacity) || ptr==At<Address>(GpuLists+0x9C))return false;
            out=list;return true;
        }
        const auto next=At<Address>(ptr+64);
        if(next==ptr)return false;
        ptr=next;
    }
    return false;
}
bool ValidRecord(const Layout &node) {
    return node.projection_ready && !node.projection_mode && node.width==320.f && node.height==240.f &&
        node.command_list_id && node.record_bytes && node.record_bytes<=0x7FFFFFFFu && node.command_capacity_bytes &&
        node.record_offset<=node.command_capacity_bytes && node.record_bytes<=node.command_capacity_bytes-node.record_offset &&
        node.record_gx_count<=16 && (node.record_offset%4)==0 && (node.record_bytes%4)==0;
}
bool CopyFor(const Layout &node,Layout &copy,Presentation p,int display,bool mini,int shift) {
    if(!ValidRecord(node))return false;
    for(const auto &row:node.draw_info.projection_mtx)for(float v:row)if(!std::isfinite(v))return false;
    copy=node;copy.prev=copy.next=nullptr;
    TransformProjection(copy.draw_info.projection_mtx,p);
    copy.width=float(p.width);copy.height=float(p.height);copy.display=display;copy.stereo_enabled=0;
    Box old{0,0,320,240};
    if(node.unk_138[0]==1){
        NativeScissor scissor;std::memcpy(&scissor,node.unk_138+4,sizeof(scissor));
        old=DecodeScissor(scissor,320,240);
        if(!Nonempty(old))return false;
    }
    const auto clip=TransformClip(old,p,mini,shift);
    if(!Nonempty(clip))return false;
    const auto scissor=EncodeScissor(clip,p.width,p.height);
    copy.unk_138[0]=1;std::memcpy(copy.unk_138+4,&scissor,sizeof(scissor));
    return true;
}
void NativeReplay(Layout *node){reinterpret_cast<ssys_ma_lyt_Layout_ReplayRecordedList_t>(ReplayAddr)(node);}
void ReplayHook(Layout *node){
    auto &hook=CTRPluginFramework::HookContext::GetCurrent();
    if(!node || node->display!=BottomDisplay || (!enabled.Get() && !map_players::Active())){hook.OriginalFunction<void>(node);return;}
    const auto m=CurrentMap();
    if(!IsNode(m,node)){hook.OriginalFunction<void>(node);return;}
    Context c;const int delta=mini_ready.Get()?Shift(m,c):0;
    if(delta){
        alignas(8) Layout copy{};
        if(CopyFor(*node,copy,Bottom(delta,c.box),BottomDisplay,false,delta)){
            hook.OriginalFunction<void>(&copy);
            ReplayPeers(m,node,copy);
        }
        // クリップ範囲に入らないノードは描かない。元の記録・木は変更しない。
        return;
    }
    hook.OriginalFunction<void>(node);
    ReplayPeers(m,node,*node);
}
const HookSpec Hooks[]={{{ReplayAddr,32,0x1962E3D5},reinterpret_cast<Address>(&ReplayHook),HookKind::Mitm}};
HookBatch batch(NativeHookBackend(),Hooks);

bool RoomForMap() {
    const auto bottom=ReadBottomScreen();
    return bottom.available && bottom.field_ready && bottom.map_enter_done && bottom.map_present && !bottom.menu_open && !bottom.other_present;
}
bool Capacity(std::uint32_t bytes,unsigned gx) {
    // 純正 GetProperty 515/516/517/518/519 が参照する選択中の管理欄そのもの。
    const auto ptr=At<Address>(GpuLists+0x9C);
    const auto write=At<Address>(g_GpuCmdPtr_addr),end=At<Address>(g_GpuCmdEnd_addr);
    if(!Readable(ptr,sizeof(GpuList)))return false;
    const auto list=At<GpuList>(ptr);
    const bool ok=list.Current(write,end) && FitsReplayBudget(end-write,bytes,gx,list.queue_count,list.queue_capacity,
        map_players::Active(),core::limits::RendererRecordBytes);
    if(!ok)DEV_ONLY(map_draw_debug.list=list.id;map_draw_debug.need=bytes;map_draw_debug.gx=gx;
        map_draw_debug.free=end>=write?unsigned(end-write):0;
        map_draw_debug.queue_count=list.queue_count;map_draw_debug.queue_capacity=list.queue_capacity);
    return ok;
}
} // namespace

Map CurrentMap(){
    if(!wired.Get())return {};
    const auto manager=At<Address>(Manager);
    if(!manager || !Readable(manager+64,1))return {};
    const unsigned kind=At<std::uint8_t>(manager+64);
    if(kind>=std::size(PartAt))return {};
    const auto screen=At<Address>(Screens+kind*sizeof(Address));
    if(!screen || !Readable(screen+ReadyAt[kind],1) ||
        !NativeMapReady(kind,At<vc_MAPBOOL_t>(vc_MAPBOOL_addr)!=0,At<std::uint8_t>(screen+ReadyAt[kind])!=0))return {};
    const auto part=screen+PartAt[kind];
    if(!Readable(part,PartBytes) || At<Address>(part)!=MapPart || At<std::uint8_t>(part+45988))return {};
    auto *layout=At<Layout*>(part+LayoutAt);auto *pane=At<NwLytPane*>(part+PaneAt);
    if(!Readable(reinterpret_cast<Address>(layout),sizeof(Layout)) || !Readable(reinterpret_cast<Address>(pane),sizeof(NwLytPane)))return {};
    if(layout->width!=320.f || layout->height!=240.f || !layout->root)return {};
    return {part,layout,pane,kind};
}
bool Wire(){wired.Set(VerifyNative(Checks) && batch.Wire()==Result::Ok);return wired.Get();}
void Shutdown(){enabled.Set(false);allowed.Set(false);mini_ready.Set(false);shifted.Set(false);wired.Set(false);batch.Shutdown();}
bool Available(){return wired.Get();}
bool SetEnabled(bool on){
    if(on && (!Available() || !InputControllerReady() || !lyt::TopOverlay()))return false;
    enabled.Set(on);
    if(!on){allowed.Set(false);mini_ready.Set(false);shifted.Set(false);}
    return true;
}
bool Active(){return enabled.Get();}
void Refresh(bool available){
    static Context previous{};static std::uint32_t epoch=0;
    Context c;
    unsigned stage=0;
    if(!enabled.Get())stage=1;
    else if(!available || !InputControllerReady())stage=2;
    else if(!RoomForMap())stage=3;
    else {c=CurrentContext(CurrentMap());if(!c.identity)stage=4;}
    const bool same=c.identity==previous.identity && c.room==previous.room;
    if(!same){if(++epoch==0)++epoch;}
    c.epoch=epoch;
    const bool ok=context_box.TryPublish(c);
    // 同じ地図を公開中だけの競合では、押している指の世代を無効にしない。
    if(!ok && same && c.identity && allowed.Get())return;
    previous=ok?c:Context{};
    allowed.Set(ok && c.identity);
    DEV_ONLY(map_refresh_debug={ok?stage:5u,c.epoch,unsigned(c.identity),c.room});
    (void)stage;
    if(!ok || !c.identity){mini_ready.Set(false);shifted.Set(false);}
}
bool FilterTouch(const InputSnapshot &input,bool unavailable){
    static Context current{};static std::uint32_t generation=0;
    const auto result=context_box.ReadIfNew(current,generation);
    if(result==core::MailRead::Busy && !unavailable && enabled.Get() && allowed.Get())
        return input.touching && touch_reserved.Get();
    const bool blocked=gesture.Step(current,input.touching,input.touch_x,input.touch_y,
        unavailable || !enabled.Get() || !allowed.Get(),mini_ready.Get());
    const auto state=gesture.State();
    motion_box.TryPublish(state);
    DEV_ONLY(map_touch_debug={unsigned(input.touching)|(unsigned(blocked)<<1)|(unsigned(unavailable)<<2)|
        (unsigned(result==core::MailRead::Busy)<<3),unsigned(input.touch_x)|(unsigned(input.touch_y)<<16),state.epoch,unsigned(state.shift)});
    (void)result;
    shifted.Set(state.shift>0);touch_reserved.Set(blocked);
    return blocked;
}
bool TouchReserved(){return InputControllerReady() && (touch_reserved.Get() || (enabled.Get() && allowed.Get() && shifted.Get() && mini_ready.Get()));}
void DrawMiniMap(int display){
    if(display!=LeftEye && display!=RightEye)return;
    const bool left=display==LeftEye;
    DEV_ONLY(++map_draw_debug.attempts);
    if(left){eyes.BeginLeft();mini_ready.Set(false);}
    if(!enabled.Get() || !allowed.Get() || !eyes.MayDraw(left))return;
    // 描画失敗は現在のフレームの通常位置へ戻すだけ。同じ地図・同じ指には影響させない。
    const auto fail=[&](unsigned stage,unsigned detail=0){
        eyes.Finish(left,false);mini_ready.Set(false);
        DEV_ONLY(map_draw_debug.stage=stage;map_draw_debug.detail=detail;map_draw_debug.eye=unsigned(display);
                 ++map_draw_debug.failures;++(left?map_draw_debug.consecutive_left:map_draw_debug.consecutive_right));
        (void)stage;(void)detail;
    };
    const auto m=CurrentMap();Context c;const int delta=Shift(m,c);
    DEV_ONLY(map_draw_debug.delta=unsigned(delta));
    if(!delta){eyes.Finish(left,false);mini_ready.Set(false);return;}
    if(!RoomForMap()){fail(1);return;}
    auto *mgr=lyt::detail::GameResourceApi().manager();
    if(!mgr){fail(2);return;}
    // 下画面は両目の後に再生・一覧解除する。毎回現行一覧から順に探す。
    std::array<Layout*,HolderCount+1> nodes{};unsigned count=0;
    bool found=false;unsigned visited=0;
    for(auto *n=mgr->bottom.head;n;){
        if(++visited>512){fail(3,visited);return;}
        if(!Readable(reinterpret_cast<Address>(n),sizeof(Layout))){fail(3,visited);return;}
        if(IsNode(m,n)){
            if(count>=nodes.size()){fail(3,count);return;}
            nodes[count++]=n;found|=n==m.layout;
        }
        auto *next=n->next;
        if(next==n){fail(3,visited);return;}
        n=next;
    }
    if(!found){fail(4,count);return;}
    // 原の map 記録が汚れていれば左目で先に記録する。下画面は同じ記録を使う。
    std::uint32_t bytes=0;unsigned gx=0;
    for(unsigned i=0;i<count;++i){
        auto &n=*nodes[i];
        if(!n.vptr || !Readable(reinterpret_cast<Address>(n.vptr),sizeof(SsysMaLayoutNodeVtable)) ||
            reinterpret_cast<Address>(n.vptr->record_pane_tree)!=RecordVirtualAddr ||
            reinterpret_cast<Address>(n.vptr->replay_recorded_list)!=ReplayAddr){fail(5,i);return;}
        if(!n.record_bytes && !n.record_dirty && n.projection_ready && &n!=m.layout)continue;
        GpuList source;
        if(!SourceList(n,source)){fail(6,n.command_list_id);return;}
        if(display==LeftEye && (n.record_dirty || !n.projection_ready)) {
            const auto destination=At<Address>(GpuLists+0x9C);
            if(!Readable(destination,sizeof(GpuList)) || !At<GpuList>(destination).Valid()){fail(7,n.command_list_id);return;}
            // 元の純正pane木の記録だけを行う。現行の選択listを復元する正規仮想入口を通す。
            reinterpret_cast<ssys_ma_lyt_Layout_RecordPaneTree_t>(RecordVirtualAddr)(&n);
            if(destination!=At<Address>(GpuLists+0x9C) || !SourceList(n,source)){fail(7,n.command_list_id);return;}
        }
        if(!n.record_bytes && &n!=m.layout)continue;
        if(!ValidRecord(n) || !source.RecordFits(n.command_list_id,n.command_capacity_bytes,n.record_offset,
                n.record_bytes,n.record_gx_offset,n.record_gx_count)){fail(8,n.command_list_id);return;}
        alignas(8) Layout probe{};
        if(!CopyFor(n,probe,Mini(),display,true,0) && &n==m.layout){fail(9,i);return;}
        if(!AddReplayBudget(n.record_bytes,n.record_gx_count,bytes,gx)){fail(10,n.record_bytes);return;}
    }
    if(!Capacity(bytes,gx)){fail(11,bytes);return;}
    reinterpret_cast<void(*)(SsysMaLayoutMgr*,int,int)>(ViewportAddr)(mgr,400,240);
    bool base_drawn=false;
    for(unsigned i=0;i<count;++i){
        alignas(8) Layout node{};
        if(!CopyFor(*nodes[i],node,Mini(),display,true,0))continue;
        NativeReplay(&node);base_drawn|=nodes[i]==m.layout;
        ReplayPeers(m,nodes[i],node);
    }
    // 通知が無いフレームにもシザーを通常の上画面へ戻す。記録長0の純正再生はシザーだけ発行する。
    alignas(8) Layout reset{};reset.width=400;reset.height=240;reset.display=display;NativeReplay(&reset);
    if(!base_drawn){fail(12,count);return;}
    DEV_ONLY(++map_draw_debug.successes;(left?map_draw_debug.consecutive_left:map_draw_debug.consecutive_right)=0);
    eyes.Finish(left,true);
    mini_ready.Set(eyes.Ready());
}
} // namespace gohan::game::map_collapse
