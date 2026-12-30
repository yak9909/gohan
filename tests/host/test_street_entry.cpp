#include "features/town_street/town_street.hpp"
#include "game/street_progress.hpp"
#include "game/reaction_exit.hpp"
#include "game/bottom_screen.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panels.hpp"
#include "core/frame.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gohan;
namespace progress=game::street_progress;
namespace panels=ui::native_panels;
namespace guard=game::save_unlock;
namespace exit_book=game::reaction_exit;
namespace {
progress::Snapshot now;
bool safe=true,enabled=false,denyRestore=false;
unsigned applies=0;
ui::LeaseStatus lease;
bool fieldReady=true;
exit_book::State closeState=exit_book::State::Clear;
std::string message;
void Frame(){core::frame::Dispatch();}
void Decide(int n){panels::Choices().Content().decision=n;Frame();}
void Next(){assert(panels::Choices().leaving);const auto shows=panels::Choices().shows;Frame();assert(panels::Choices().shows==shows);panels::Choices().Drain();Frame();}
}
namespace gohan::game::street_progress {
bool Wire(){enabled=true;return true;}
void Shutdown(){enabled=false;}
bool Read(Snapshot &out, guard::Refusal *why){
    if(why)*why=!enabled||!safe?guard::Refusal::Saving:guard::Refusal::None;
    if(!enabled||!safe)return false;
    out=now;return true;
}
Result Apply(const Snapshot &selected,Shop shop,unsigned stage,bool *restored){
    ++applies;assert(Same(selected,now));
    if(denyRestore){*restored=false;return Result::Failed;}
    Plan p;const auto r=BuildPlan(now.state,shop,stage,p);assert(r==Result::Ok);
    for(unsigned i=0;i<p.count;++i){const auto e=p.edits[i];now.state[e.field]=e.value;}return r;
}
}
namespace gohan::game {
BottomScreenSnapshot ReadBottomScreen(){BottomScreenSnapshot s;s.field_ready=fieldReady;return s;}
}
namespace gohan::game::reaction_exit {
State Close(Session &){return closeState;}
}
namespace gohan::ui::bottom_screen_lease {
LeaseStatus Status(){return lease;}
}
namespace gohan::menu {
bool PostText(const char*,const char *m,bool){message=m;return true;}
}
int main(){
    now.garden=1;now.player=2;now.scene=3;now.actor=4;now.player_id=5;now.town_id=6;
    const auto &feature=features::town_street::Feature();const auto bindings=features::town_street::Bindings();
    assert(bindings.size()==1&&bindings[0].item==menu::u16(menu::MenuId::TownStreet));
    const auto trigger=bindings[0].trigger.run;assert(feature.Wire());Frame();assert(trigger);
    const auto open=[&]{const auto result=trigger();if(result==menu::Result::Ok)Frame();return result;};
    panels::Catalog().used=true;assert(open()==menu::Result::Busy&&!panels::Choices().used);panels::Catalog().used=false;
    safe=false;assert(open()==menu::Result::Told&&!panels::Choices().used);safe=true;assert(message.find("セーブ")!=std::string::npos);
    closeState=exit_book::State::Waiting;fieldReady=false;
    assert(open()==menu::Result::Ok&&!panels::Choices().used);
    closeState=exit_book::State::Clear;Frame();assert(!panels::Choices().used);
    fieldReady=true;Frame();assert(panels::Choices().used);
    Decide(5);Next();assert(!panels::Choices().used&&!applies);
    assert(open()==menu::Result::Ok&&panels::Choices().lines.size()==6);
    Decide(5);Next();assert(!panels::Choices().used&&!applies);
    // 施設→続き→靴店→完成→明示決定。途中のフレームで保存しない。
    assert(open()==menu::Result::Ok);Decide(4);Next();assert(panels::Choices().lines.size()==5);
    Decide(2);Next();assert(panels::Choices().lines.front().starts_with(u"今:"));
    Decide(2);Next();assert(panels::Choices().lines.size()==2&&panels::Choices().cancel==0&&!applies);
    Decide(1);assert(!applies);
    lease.drained=false;panels::Choices().Drain();Frame();assert(!applies);
    lease.drained=true;Frame();assert(applies==1&&progress::Stage(now.state,progress::Shop::Shoes)==2);
    assert(!panels::Choices().used);
    // 途中の場面交替は次画面が出る前に拒否。取消・再実行は無変更。
    assert(open()==menu::Result::Ok);++now.scene;Decide(0);Next();assert(applies==1&&!panels::Choices().used);
    assert(open()==menu::Result::Ok);Decide(0);Next();Decide(1);Next();Decide(0);Next();assert(applies==1);
    assert(open()==menu::Result::Ok);assert(open()==menu::Result::Ok&&panels::Choices().leaving);Next();assert(applies==1);
    // 最終確認後、保存側が復元に失敗した場合は成功通知を出さない。
    assert(open()==menu::Result::Ok);Decide(0);Next();Decide(1);Next();denyRestore=true;Decide(1);assert(applies==1);Next();assert(applies==2&&message.find("セーブせず")!=std::string::npos);denyRestore=false;
    assert(open()==menu::Result::Ok);panels::Choices().waiting=true;for(unsigned i=0;i<300;++i)Frame();assert(panels::Choices().leaving&&applies==2);Next();
    assert(open()==menu::Result::Ok);feature.Shutdown();assert(!enabled&&panels::Choices().leaving);Frame();assert(applies==2);
    std::puts("street menu binding, panel retirement, explicit apply and cancellation: OK");
}
