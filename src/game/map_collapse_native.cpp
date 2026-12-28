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
constexpr Address ViewportAddr=0x005692DC;
constexpr Address Screens=vc_MAPBOOL_addr+4, Manager=vc_MAPBOOL_addr+0x1C;
constexpr Address MapPart=0x008E82AC;
constexpr unsigned PartAt[]={2684,972,972,972,3508,1812};
constexpr unsigned PartBytes=46060, PaneAt=45900, LayoutAt=45812, RangeAt=45972;
constexpr unsigned HolderBase=4, HolderStride=788, HolderNode=264, HolderCount=58, OwnHolder=44132;
constexpr int BottomDisplay=0x401, LeftEye=0x400, RightEye=0x410;
constexpr CodeCheck Checks[]={{RecordAddr,32,0xD2D7F049},{ViewportAddr,32,0x228BDA98},
    {GpuCmd_GetProperty_addr,32,0xF0AD58AF},{0x00222BC8,32,0xF4100EF2},{0x00220350,32,0x8CABD0F8},
    {0x0060DA4C,32,0xF7FD8183},{0x004B8C34,32,0x745E78D5}};
core::Signal wired, enabled, allowed, touch_reserved, shifted, mini_ready, gpu_failed;
Eyes eyes; // 描画スレッドだけが操作する。
core::Mailbox<Context> context_box;
core::Mailbox<MotionState> motion_box;
Gesture gesture; // 入力のフックだけが操作する。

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
    return c.identity && c.identity==s.identity && c.room==s.room && current.identity==c.identity &&
        current.room==c.room && current.epoch==s.epoch ? std::clamp(s.shift,0,FoldShift(c.box)) : 0;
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
        float xywh[4];std::memcpy(xywh,node.unk_138+4,sizeof(xywh));
        for(float f:xywh)if(!std::isfinite(f)||std::abs(f)>4096)return false;
        if(xywh[2]<=0 || xywh[3]<=0)return false;
        old={std::max(0,int(std::floor(xywh[0]))),std::max(0,int(std::floor(xywh[1]))),
            std::min(320,int(std::ceil(xywh[0]+xywh[2]))),std::min(240,int(std::ceil(xywh[1]+xywh[3])))};
    }
    const auto clip=TransformClip(old,p,mini,shift);
    if(!Nonempty(clip))return false;
    float xywh[]={float(clip.left),float(clip.top),float(clip.right-clip.left),float(clip.bottom-clip.top)};
    copy.unk_138[0]=1;std::memcpy(copy.unk_138+4,xywh,sizeof(xywh));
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
    // 通知の最大記録分も残し、GPUリストを拡張しない。
    const auto write=At<Address>(g_GpuCmdPtr_addr),end=At<Address>(g_GpuCmdEnd_addr);
    if(!write || end<write)return false;
    const auto property=reinterpret_cast<GpuCmd_GetProperty_t>(GpuCmd_GetProperty_addr);
    unsigned id=0,count=0,capacity=0,base=0,command_capacity=0;
    property(519,&id);if(!id)return false;
    property(515,&count);property(517,&capacity);property(518,&base);property(516,&command_capacity);
    return base && write>=base && end-base==command_capacity &&
        FitsReplayBudget(end-write,bytes,gx,count,capacity,map_players::Active(),core::limits::RendererRecordBytes);
}
} // namespace

Map CurrentMap(){
    if(!wired.Get() || !At<vc_MAPBOOL_t>(vc_MAPBOOL_addr))return {};
    const auto manager=At<Address>(Manager);
    if(!manager || !Readable(manager+64,1))return {};
    const unsigned kind=At<std::uint8_t>(manager+64);
    if(kind>=std::size(PartAt))return {};
    const auto screen=At<Address>(Screens+kind*sizeof(Address));
    if(!screen)return {};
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
    if(enabled.Get() && available && InputControllerReady() && !gpu_failed.Take() && RoomForMap())c=CurrentContext(CurrentMap());
    if(c.identity!=previous.identity || c.room!=previous.room){if(++epoch==0)++epoch;}
    c.epoch=epoch;
    const bool ok=context_box.TryPublish(c);
    previous=ok?c:Context{};
    allowed.Set(ok && c.identity);
    if(!ok || !c.identity){mini_ready.Set(false);shifted.Set(false);}
}
bool FilterTouch(const InputSnapshot &input,bool unavailable){
    static Context current{};static std::uint32_t generation=0;
    const auto result=context_box.ReadIfNew(current,generation);
    const bool blocked=gesture.Step(current,input.touching,input.touch_x,input.touch_y,
        unavailable || !enabled.Get() || !allowed.Get() || result==core::MailRead::Busy);
    const auto state=gesture.State();
    motion_box.TryPublish(state);
    shifted.Set(state.shift>0);touch_reserved.Set(blocked);
    return blocked;
}
bool TouchReserved(){return InputControllerReady() && (touch_reserved.Get() || (enabled.Get() && allowed.Get() && shifted.Get()));}
void DrawMiniMap(int display){
    if(display!=LeftEye && display!=RightEye)return;
    const bool left=display==LeftEye;
    if(left){eyes.BeginLeft();mini_ready.Set(false);}
    if(!enabled.Get() || !allowed.Get() || !eyes.MayDraw(left))return;
    const auto fail=[&]{eyes.Finish(left,false);gpu_failed.Set();mini_ready.Set(false);};
    const auto m=CurrentMap();Context c;const int delta=Shift(m,c);
    if(!delta){eyes.Finish(left,false);mini_ready.Set(false);return;}
    if(!RoomForMap()){fail();return;}
    auto *mgr=lyt::detail::GameResourceApi().manager();
    if(!mgr){fail();return;}
    // 下画面は両目の後に再生・一覧解除する。毎回現行一覧から順に探す。
    std::array<Layout*,HolderCount+1> nodes{};unsigned count=0;
    bool found=false;unsigned visited=0;
    for(auto *n=mgr->bottom.head;n;){
        if(++visited>512){fail();return;}
        if(!Readable(reinterpret_cast<Address>(n),sizeof(Layout))){fail();return;}
        if(IsNode(m,n)){
            if(count>=nodes.size()){fail();return;}
            nodes[count++]=n;found|=n==m.layout;
        }
        auto *next=n->next;
        if(next==n){fail();return;}
        n=next;
    }
    if(!found){fail();return;}
    // 原の map 記録が汚れていれば左目で先に記録する。下画面は同じ記録を使う。
    std::uint32_t bytes=0;unsigned gx=0;
    for(unsigned i=0;i<count;++i){
        auto &n=*nodes[i];
        if(!n.vptr || !Readable(reinterpret_cast<Address>(n.vptr),sizeof(SsysMaLayoutNodeVtable)) ||
            reinterpret_cast<Address>(n.vptr->record_pane_tree)!=RecordAddr ||
            reinterpret_cast<Address>(n.vptr->replay_recorded_list)!=ReplayAddr){fail();return;}
        if(display==LeftEye && (n.record_dirty || !n.projection_ready))reinterpret_cast<ssys_ma_lyt_Layout_RecordPaneTree_t>(RecordAddr)(&n);
        if(!n.record_bytes && &n!=m.layout)continue;
        if(!ValidRecord(n)){fail();return;}
        alignas(8) Layout probe{};
        if(!CopyFor(n,probe,Mini(),display,true,0) && &n==m.layout){fail();return;}
        if(!AddReplayBudget(n.record_bytes,n.record_gx_count,bytes,gx)){fail();return;}
    }
    if(!Capacity(bytes,gx)){fail();return;}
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
    if(!base_drawn){fail();return;}
    eyes.Finish(left,true);
    mini_ready.Set(eyes.Ready());
}
} // namespace gohan::game::map_collapse
