#include "features/town_street/town_street.hpp"
#include "features/town_street/flow.hpp"
#include "core/frame.hpp"
#include "game/street_progress.hpp"
#include "game/reaction_exit.hpp"
#include "game/bottom_screen.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include "ui/lease/bottom_screen_lease.hpp"

namespace gohan::features::town_street {
namespace {
constexpr const char *Title="商店街の変更";
constexpr unsigned MaxWait=300;
namespace panels=ui::native_panels;
namespace guard=game::save_unlock;
namespace reaction_exit=game::reaction_exit;
Flow flow;
progress::Snapshot selected;
bool ready=false,displayed=false,starting=false,committing=false;
reaction_exit::Session reactionSession;
std::uint32_t serial=0;
unsigned waited=0;
void Finish(){
    auto &panel=panels::Choices();
    if(displayed&&panel.Generation()==serial)panel.Close();
    displayed=starting=committing=false;reactionSession={};
    serial=waited=0;flow.Close();selected={};
}
void Failed(const char *why){menu::PostText(Title,why,true);Finish();}
bool Free(){
    const auto lease=ui::bottom_screen_lease::Status();
    return !lease.requested&&!lease.hidden&&!lease.restoring&&lease.restored&&lease.drained&&!lease.stopping&&
        !panels::Choices().InUse()&&!panels::Catalog().InUse();
}
bool Show(){
    if(!Free())return false;
    auto &panel=panels::Choices();
    auto rows=flow.Describe();
    if(!panel.Show(std::move(rows.lines),rows.cancel))return false;
    displayed=true;serial=panel.Generation();waited=0;return true;
}
bool SameOwnerAndState(){
    progress::Snapshot now;
    guard::Refusal why=guard::Refusal::Unavailable;
    if(!progress::Read(now,&why)){Failed(guard::ReasonText(why));return false;}
    if(!progress::Same(selected,now)){Failed(guard::ReasonText(guard::Refusal::Person));return false;}
    return true;
}
menu::Result Open(){
    if(!ready)return menu::Result::Unsupported;
    if(flow.Active()){Finish();return menu::Result::Ok;}
    if(!Free())return menu::Result::Busy;
    guard::Refusal why=guard::Refusal::Unavailable;
    if(!progress::Read(selected,&why)){menu::PostText(Title,guard::ReasonText(why),true);return menu::Result::Told;}
    flow.Begin(selected.state);
    starting=true;serial=panels::Choices().Generation();waited=0;
    return menu::Result::Ok;
}
void Step(){
    if(!flow.Active())return;
    auto &panel=panels::Choices();
    if((serial||starting)&&panel.Generation()!=serial){Failed("別の画面が開いたため中止しました");return;}
    if(starting){
        if(!Free()){Failed("別の画面が開いたため中止しました");return;}
        if(!SameOwnerAndState())return;
        {
            const auto state=reaction_exit::Close(reactionSession);
            if(state==reaction_exit::State::Unsupported){Failed("リアクション帳を閉じてから使ってください");return;}
            if(state==reaction_exit::State::Waiting){
                if(++waited>=MaxWait)Failed("リアクション帳が閉じなかったため中止しました");
                return;
            }
        }
        if(!game::ReadBottomScreen().field_ready){
            if(++waited>=MaxWait)Failed("画面が戻らないため中止しました");
            return;
        }
        if(Show())starting=false;
        else if(++waited>=MaxWait)Failed("一覧を出せませんでした");
        return;
    }
    if(!displayed){
        // 純正の復帰と資源返却が完了してから次の一覧・書込みへ進む。
        if(!Free()||!game::ReadBottomScreen().field_ready){
            if(++waited>=MaxWait)Failed("画面が戻らないため中止しました");
            return;
        }
        if(!SameOwnerAndState())return;
        if(!committing){
            if(!Show()&&++waited>=MaxWait)Failed("一覧を出せませんでした");
            return;
        }
        bool restored=true;
        const auto result=progress::Apply(selected,flow.Selected(),flow.Desired(),&restored);
        Finish();
        if(!restored)menu::PostText(Title,"元に戻せませんでした。セーブせず終了してください",true);
        else if(result==game::Result::Ok)menu::PostText(Title,"変更しました。商店街に入り直してください");
        else if(result==game::Result::NotReady)menu::PostText(Title,"村か画面の状態が変わったため中止しました",true);
        else menu::PostText(Title,"変更できませんでした",true);
        return;
    }
    const int row=panel.Content().TakeDecision();
    if(row<0){
        if(panel.InUse()){
            if(panel.Waiting()&&++waited>=MaxWait)Failed("一覧を出せませんでした");
            else if(!panel.Waiting())waited=0;
            return;
        }
        if(const char *why=panel.Content().Failure();*why)menu::PostText(Title,why,true);
        displayed=false;Finish();return;
    }
    const auto next=flow.Decide(row);
    panel.Close();displayed=false;waited=0;
    if(next==Flow::Next::Close){Finish();return;}
    if(next==Flow::Next::Invalid){Failed("この状態は変更できません");return;}
    committing=next==Flow::Next::Apply;
}
bool Wire(){
    ready=progress::Wire();if(!ready)return true;
    const auto r=core::frame::Global().Add(Step,47).result;
    if(r==core::frame::Result::Queued||r==core::frame::Result::Unchanged)return true;
    progress::Shutdown();ready=false;return false;
}
void Shutdown(){core::frame::Global().Remove(Step);ready=false;Finish();progress::Shutdown();}
const menu::Bound bindings[]{GOHAN_ITEM(menu::MenuId::TownStreet,menu::Trigger{.run=Open})};
const core::Feature feature{"town_street",Wire,Shutdown,core::ShutdownStage::Other};
}
const core::Feature &Feature(){return feature;}
std::span<const menu::Bound> Bindings(){return bindings;}
} // namespace gohan::features::town_street
