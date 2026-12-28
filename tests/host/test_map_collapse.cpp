#include "game/map_collapse_model.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace gohan::game::map_collapse;
namespace {
constexpr Context Field{42,0,{16,12,304,202}};
bool Near(float a,float b){return std::abs(a-b)<.0001f;}
void Gestures(){
    Gesture g;
    // 通常の地図タップ、下画面タブは予約しない。
    assert(!g.Step(Field,true,120,80,false));assert(g.State().shift==0);
    assert(!g.Step(Field,false,0,0,false));
    assert(!g.Step(Field,true,18,222,false));assert(!g.Step(Field,false,0,0,false));
    // 上に引く。端の帯外から始めた移動は通常入力のまま。
    assert(!g.Step(Field,true,160,170,false));assert(!g.Step(Field,true,160,90,false));
    assert(!g.Step(Field,false,0,0,false));
    assert(g.Step(Field,true,160,207,false));assert(g.State().shift==0);
    assert(g.Step(Field,true,160,130,false));assert(g.State().shift==77);
    assert(g.Step(Field,true,160,3,false));assert(g.State().shift==186);
    assert(!g.Step(Field,false,0,0,false));assert(g.State().shift==186);
    // 隠れた地図のタップは閉じたまま消費し、タブは通す。
    assert(g.Step(Field,true,80,90,false));assert(!g.Step(Field,false,0,0,false));
    assert(g.State().shift==186);
    assert(!g.Step(Field,true,20,220,false));assert(!g.Step(Field,false,0,0,false));
    // 展開の短いタップは状態を変えない。
    assert(g.Step(Field,true,160,9,false));assert(!g.Step(Field,false,0,0,false));assert(g.State().shift==186);
    assert(g.Step(Field,true,160,9,false));assert(g.Step(Field,true,160,190,false));assert(g.State().shift==5);
    assert(!g.Step(Field,false,0,0,false));assert(g.State().shift==0);
    // 貸出・OFF・部屋移動で原状へ戻す。途中の指は離すまで予約。
    assert(g.Step(Field,true,160,209,false));assert(g.Step(Field,true,160,130,false));
    assert(g.Step(Field,true,160,100,true));assert(g.State().shift==0);
    constexpr Context Other{43,1,{16,12,304,202}};
    assert(g.Step(Other,true,160,80,false));assert(!g.Step(Other,false,0,0,false));
    assert(!g.Step(Other,true,160,80,false));assert(!g.Step(Other,false,0,0,false));
    assert(g.Step(Other,true,160,209,false));assert(g.Step(Other,true,160,100,false));assert(!g.Step(Other,false,0,0,false));
    assert(g.State().identity==43 && g.State().shift==186);
    assert(!g.Step(Field,false,0,0,false));assert(g.State().identity==42 && g.State().shift==0);
    auto reused=Field;reused.epoch=1;
    assert(g.Step(Field,true,160,209,false));assert(g.Step(Field,true,160,80,false));
    assert(g.Step(reused,true,160,60,false));assert(g.State().shift==0);
    assert(!g.Step(reused,false,0,0,false));assert(g.State().epoch==1);

    // 無効な地図、狭い地図の範囲、上下端での操作。
    assert(!g.Step({},true,160,0,false));assert(!g.Step({},false,0,0,false));
    constexpr Context NoMargin{44,0,{0,0,320,240}};
    assert(g.Step(NoMargin,true,160,235,false));assert(g.Step(NoMargin,true,160,0,false));assert(!g.Step(NoMargin,false,0,0,false));
    assert(g.State().shift==224);
}
void Stereo(){
    Eyes eyes;assert(!eyes.MayDraw(false)&&!eyes.Ready());
    eyes.BeginLeft();assert(eyes.MayDraw(true));eyes.Finish(true,false);assert(!eyes.Ready()&&!eyes.MayDraw(false));
    eyes.BeginLeft();eyes.Finish(true,true);assert(eyes.Ready()&&eyes.MayDraw(false));
    eyes.Finish(false,false);assert(!eyes.Ready());
    eyes.BeginLeft();eyes.Finish(true,true);assert(eyes.Ready()); // 右目の無い場合
    eyes.Finish(false,true);assert(eyes.Ready());
}
void Projection(){
    // 回転済み純正直交投影。世界の上端/下端/左右端を同次座標から画素へ戻す。
    const auto matrix=[](float (&m)[4][4]){m[0][1]=2.f/240;m[1][0]=-2.f/320;m[2][2]=1;m[3][3]=1;};
    float m[4][4]{};matrix(m);TransformProjection(m,Bottom(186,Field.box));
    assert(Near(m[0][3],2.f*186/240));assert(Near(m[1][0],-2.f/320));
    float y=120-(m[0][1]*(120-202)+m[0][3])*120;
    assert(Near(y,16));
    float mini[4][4]{};matrix(mini);TransformProjection(mini,Mini());
    const auto sx=[&](float x){return 200-(mini[1][0]*x+mini[1][3])*200;};
    const auto sy=[&](float y){return 120-(mini[0][1]*y+mini[0][3])*120;};
    assert(Near(sx(-160),266)&&Near(sx(160),394)&&Near(sy(120),138)&&Near(sy(-120),234));
    auto box=TransformClip({0,0,320,240},Mini(),true,0);
    assert(box.left==266&&box.top==138&&box.right==394&&box.bottom==234);
    box=TransformClip({16,12,304,202},Bottom(186,Field.box),false,186);
    assert(box.left==16&&box.top==0&&box.right==304&&box.bottom==16);
    assert(!Nonempty(TransformClip({0,0,320,60},Bottom(186,Field.box),false,186)));
    // 他者アイコンや本人は同一の投影を使うので相対位置が変わらない。
    assert(Near(sx(40)-sx(0),16)&&Near(sy(0)-sy(20),8));
}
void Budget(){
    std::uint32_t bytes=0;unsigned gx=0;
    assert(AddReplayBudget(4096,16,bytes,gx)&&bytes==6144&&gx==18);
    assert(!AddReplayBudget(0,1,bytes,gx)&&!AddReplayBudget(0x80000000u,1,bytes,gx));
    assert(!AddReplayBudget(32,17,bytes,gx)&&bytes==6144&&gx==18);
    auto overflow=std::numeric_limits<std::uint32_t>::max()-1024u; const auto old=overflow;
    assert(!AddReplayBudget(2048,1,overflow,gx)&&overflow==old&&gx==18);
    assert(FitsReplayBudget(0x100000,bytes,gx,12,128,true,212992));
    const auto exact=std::size_t(bytes)+53248u+0x40000u+4096u;
    assert(FitsReplayBudget(exact,bytes,gx,12,62,true,212992));
    assert(!FitsReplayBudget(exact-1,bytes,gx,12,62,true,212992));
    assert(!FitsReplayBudget(exact,bytes,gx,12,61,true,212992));
    assert(!FitsReplayBudget(exact,bytes,gx,130,128,true,212992));
    assert(!FitsReplayBudget(1,0xFFFFFFFFu,gx,0,128,true,212992));
}
}
int main(){Gestures();Projection();Stereo();Budget();std::puts("map collapse: gestures/projection/scissor/budget OK");}
