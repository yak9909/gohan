#include "game/street_progress.hpp"
#include "features/town_street/flow.hpp"
#include <cassert>
#include <cstdio>
#include <set>
using namespace gohan::game;
namespace s=gohan::game::street_progress;
using gohan::features::town_street::Flow;
namespace {
s::Snapshot current;
unsigned reads=0,writes=0,encryptions=0,failRead=0,failWrite=0;
bool failEncrypt=false,moveAfterEncrypt=false,failLoad=false,failRestore=false;
s::Field denied=s::Field::Count;
std::set<s::Field> touched;
constexpr s::Field shopField[]{s::Field::Nook,s::Field::Fortune,s::Field::Dream,s::Field::Club,s::Field::Museum,s::Field::Hair,s::Field::Shoes};
void Reset(){
    current={};current.garden=1;current.player=2;current.scene=3;current.actor=4;current.player_id=5;current.town_id=6;
    reads=writes=encryptions=failRead=failWrite=0;failEncrypt=moveAfterEncrypt=failLoad=failRestore=false;denied=s::Field::Count;touched.clear();
    current.state[s::Field::NookDate]=53;current.state[s::Field::NookDays]=9;current.state[s::Field::NookFirst]=12;
    current.state[s::Field::History2]=1;current.state[s::Field::History3]=0x80;current.state[s::Field::History4]=0x40;
    current.state[s::Field::NookSpent]=888;current.state[s::Field::LeifSpent]=999;current.state[s::Field::ShoesSpent]=111;
}
bool Read(s::Snapshot &out){if(++reads==failRead)return false;out=current;return true;}
bool Writable(const s::Snapshot &,s::Field f){return f!=denied;}
bool Store(const s::Snapshot &,s::Field f,std::uint64_t v){
    ++writes;touched.insert(f);if(failRestore&&writes>failWrite)return false;current.state[f]=v;return writes!=failWrite; // 途中書き込み後の失敗も模擬する
}
bool Load(const s::Snapshot &,s::Field f,std::uint64_t &v){if(failLoad){failLoad=false;return false;}v=current.state[f];return true;}
bool Encrypt(std::uint32_t v,std::uint64_t &out){++encryptions;if(failEncrypt)return false;out=std::uint64_t(v)|0xABCDEF0000000000ULL;if(moveAfterEncrypt)current.scene++;return true;}
const s::Access access{Read,Writable,Store,Load,Encrypt};
std::uint64_t Enc(std::uint32_t v){return std::uint64_t(v)|0xABCDEF0000000000ULL;}
void CheckRows(Flow &flow){const auto rows=flow.Describe();assert(rows.lines.size()<=6 && rows.cancel>=0 && unsigned(rows.cancel)<rows.lines.size());for(const auto &line:rows.lines)assert(!line.empty()&&line.size()<=16);}
}
int main(){
    // 候補の各段階・再選択・許可範囲・疎なフィールド幅を調べる。
    const unsigned counts[]{5,2,2,3,2,3,3};
    for(unsigned shop=0;shop<s::ShopCount;++shop){
        assert(s::Stages(s::Shop(shop))==counts[shop]);
        for(unsigned from=0;from<counts[shop];++from)for(unsigned to=0;to<counts[shop];++to){
            Reset();current.state[shopField[shop]]=from;current.state[s::Field::NookNext]=from%5;
            auto before=current; s::Plan plan;
            assert(s::BuildPlan(before.state,s::Shop(shop),to,plan)==Result::Ok);
            assert((plan.count==0)==(from==to));std::set<s::Field> planned;
            for(unsigned i=0;i<plan.count;++i){const auto f=plan.edits[i].field;assert(planned.insert(f).second);const auto d=s::Fields[unsigned(f)];assert(d.width==1||d.width==4||d.width==8);}
            assert(s::ApplyWith(before,s::Shop(shop),to,access)==Result::Ok);
            assert(s::Stage(current.state,s::Shop(shop))==int(to));assert(touched==planned);
            for(unsigned j=0;j<s::Fields.size();++j)if(!planned.count(s::Field(j)))assert(current.state[s::Field(j)]==before.state[s::Field(j)]);
        }
    }
    Reset(); auto before=current;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::Ok);
    assert(current.state[s::Field::NookNext]==4&&current.state[s::Field::Leif]==4&&current.state[s::Field::NookSpent]==Enc(100000));
    assert(current.state[s::Field::NookDate]==0x7FFFFFFFFFFFFFFFULL&&current.state[s::Field::NookDays]==0&&current.state[s::Field::NookFirst]==0);
    assert(current.state[s::Field::History2]==0xE1&&current.state[s::Field::History3]==0x81&&current.state[s::Field::History4]==0x42);
    before=current;assert(s::ApplyWith(before,s::Shop::Nookling,0,access)==Result::Ok);
    assert(current.state[s::Field::Leif]==0&&current.state[s::Field::LeifDays]==5&&current.state[s::Field::LeifWait]==30&&current.state[s::Field::LeifSpent]==Enc(0));
    assert(current.state[s::Field::History2]==0xE1&&current.state[s::Field::History3]==0x81&&current.state[s::Field::History4]==0x42);
    Reset(); before=current;assert(s::ApplyWith(before,s::Shop::Club,2,access)==Result::Ok);
    assert(current.state[s::Field::History3]==0x88);
    before=current;assert(s::ApplyWith(before,s::Shop::Club,1,access)==Result::Ok&&current.state[s::Field::ClubDays]==5);
    Reset();before=current;assert(s::ApplyWith(before,s::Shop::Hair,1,access)==Result::Ok&&current.state[s::Field::HairDays]==3);
    before=current;assert(s::ApplyWith(before,s::Shop::Hair,2,access)==Result::Ok&&current.state[s::Field::HairDays]==0&&current.state[s::Field::History3]==0x82);
    Reset();before=current;assert(s::ApplyWith(before,s::Shop::Shoes,2,access)==Result::Ok&&current.state[s::Field::ShoesWait]==7&&current.state[s::Field::History3]==0x84);
    before=current;assert(s::ApplyWith(before,s::Shop::Shoes,0,access)==Result::Ok&&current.state[s::Field::ShoesDays]==10&&current.state[s::Field::ShoesSpent]==Enc(0));
    Reset();before=current;assert(s::ApplyWith(before,s::Shop::Fortune,1,access)==Result::Ok&&current.state[s::Field::History3]==0x90);
    before=current;assert(s::ApplyWith(before,s::Shop::Dream,1,access)==Result::Ok&&current.state[s::Field::History3]==0xB0);
    before=current;assert(s::ApplyWith(before,s::Shop::Museum,1,access)==Result::Ok&&current.state[s::Field::History4]==0x44&&current.state[s::Field::MuseumDays]==7);
    before=current;assert(s::ApplyWith(before,s::Shop::Museum,0,access)==Result::Ok&&current.state[s::Field::MuseumDays]==0&&current.state[s::Field::History4]==0x44);
    // 不正段階、別の村、選択後に進んだ値、暗号化・権限・書込み・読戻し失敗では元の値を保持する。
    Reset();before=current;assert(s::ApplyWith(before,s::Shop::Nookling,5,access)==Result::Unsupported&&!writes);
    current.state[s::Field::NookNext]=255;before=current;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::Unsupported&&!writes);
    Reset();before=current;current.player_id++;assert(s::ApplyWith(before,s::Shop::Club,2,access)==Result::NotReady&&!writes);
    Reset();before=current;current.state[s::Field::Nook]=1;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::NotReady&&!writes);
    Reset();before=current;failRead=2;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::NotReady&&!writes);
    Reset();before=current;denied=s::Field::Nook;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::NotReady&&!writes&&!encryptions);
    Reset();before=current;failEncrypt=true;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::Failed&&!writes&&current==before);
    Reset();before=current;moveAfterEncrypt=true;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::NotReady&&!writes);
    Reset();before=current;failWrite=3;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::Failed&&current==before);
    Reset();before=current;failLoad=true;assert(s::ApplyWith(before,s::Shop::Nookling,4,access)==Result::Failed&&current==before);
    Reset();before=current;failWrite=3;failRestore=true;bool restored=true;assert(s::ApplyWith(before,s::Shop::Nookling,4,access,&restored)==Result::Failed&&!restored&&current!=before);
    // 2ページの施設選択→現在値先頭の段階選択→明示確認。取消の経路をすべて通す。
    Reset(); Flow flow;
    for(unsigned shop=0;shop<s::ShopCount;++shop){
        flow.Begin(current.state);CheckRows(flow);
        if(shop>=4){assert(flow.Decide(4)==Flow::Next::Show);CheckRows(flow);}
        assert(flow.Decide(int(shop>=4?shop-4:shop))==Flow::Next::Show&&flow.Selected()==s::Shop(shop));CheckRows(flow);
        assert(flow.Describe().lines.front().starts_with(u"今:"));
        assert(flow.Decide(0)==Flow::Next::Close&&!flow.Active());
        flow.Begin(current.state);if(shop>=4)flow.Decide(4);flow.Decide(int(shop>=4?shop-4:shop));
        assert(flow.Decide(1)==Flow::Next::Show&&flow.Desired()==1);CheckRows(flow);
        assert(flow.Decide(0)==Flow::Next::Close&&!flow.Active());
        flow.Begin(current.state);if(shop>=4)flow.Decide(4);flow.Decide(int(shop>=4?shop-4:shop));flow.Decide(1);
        assert(flow.Decide(1)==Flow::Next::Apply);flow.Close();
    }
    flow.Begin(current.state);assert(flow.Decide(5)==Flow::Next::Close);
    flow.Begin(current.state);assert(flow.Decide(4)==Flow::Next::Show);assert(flow.Decide(3)==Flow::Next::Show);assert(flow.Current()==Flow::Page::First);
    flow.Decide(4);assert(flow.Decide(4)==Flow::Next::Close);
    flow.Begin(current.state);flow.Decide(0);assert(flow.Decide(5)==Flow::Next::Close);
    current.state[s::Field::Nook]=7;flow.Begin(current.state);assert(flow.Decide(0)==Flow::Next::Invalid&&!flow.Active());
    std::puts("street progress stages, narrow transaction and selection: OK");
}
