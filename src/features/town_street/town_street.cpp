#include "features/town_street/town_street.hpp"
#include "features/town_street/flow.hpp"
#include "core/frame.hpp"
#include "game/street_progress.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"

namespace gohan::features::town_street {
namespace {
constexpr const char *Title="商店街の変更";
constexpr unsigned MaxWait=180;
Flow flow;
progress::Snapshot selected;
bool ready=false, displayed=false;
unsigned waited=0;
void Finish(){
    if(displayed)ui::native_panels::Choices().Close();
    displayed=false;waited=0;flow.Close();selected={};
}
bool Show(){
    auto &panel=ui::native_panels::Choices();
    if(panel.InUse()||ui::native_panels::Catalog().InUse())return false;
    auto rows=flow.Describe();
    if(!panel.Show(std::move(rows.lines),rows.cancel))return false;
    displayed=true;waited=0;return true;
}
menu::Result Open(){
    if(!ready)return menu::Result::Unsupported;
    if(flow.Active()){Finish();return menu::Result::Ok;}
    if(ui::native_panels::Choices().InUse()||ui::native_panels::Catalog().InUse())return menu::Result::Busy;
    if(!progress::Read(selected)){menu::PostText(Title,"自分の村の屋外で使えます",true);return menu::Result::Told;}
    flow.Begin(selected.state);
    if(!Show()){Finish();return menu::Result::Busy;}
    return menu::Result::Ok;
}
void Step(){
    if(!flow.Active())return;
    auto &panel=ui::native_panels::Choices();
    if(!displayed){
        // 前の画面の退場・描画資源返却を待つ。別の一覧を閉じることはしない。
        if(!Show()&&++waited>=MaxWait){menu::PostText(Title,"一覧を出せませんでした",true);Finish();}
        return;
    }
    const int row=panel.Content().TakeDecision();
    if(row<0){
        if(panel.InUse()){
            if(panel.Waiting()&&++waited>=MaxWait){menu::PostText(Title,"一覧を出せませんでした",true);Finish();}
            else if(!panel.Waiting())waited=0;
            return;
        }
        if(const char *why=panel.Content().Failure();*why)menu::PostText(Title,why,true);
        displayed=false;Finish();return;
    }
    const auto next=flow.Decide(row);
    panel.Close();displayed=false;waited=0;
    if(next==Flow::Next::Close){Finish();return;}
    if(next==Flow::Next::Invalid){menu::PostText(Title,"この状態は変更できません",true);Finish();return;}
    if(next==Flow::Next::Show){
        progress::Snapshot now;
        if(!progress::Read(now)||!progress::Same(selected,now)){
            menu::PostText(Title,"村の状態が変わりました",true);Finish();}
        return;
    }
    bool restored=true;
    const auto result=progress::Apply(selected,flow.Selected(),flow.Desired(),&restored);
    Finish();
    if(!restored)menu::PostText(Title,"元に戻せませんでした。セーブせず終了してください",true);
    else if(result==game::Result::Ok)menu::PostText(Title,"変更しました。商店街に入り直してください");
    else if(result==game::Result::NotReady)menu::PostText(Title,"村の状態が変わりました",true);
    else menu::PostText(Title,"変更できませんでした",true);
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
