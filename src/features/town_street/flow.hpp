#pragma once
#include "game/street_progress.hpp"
#include <string>
#include <vector>

namespace gohan::features::town_street {
namespace progress = game::street_progress;
// 純正の6行の選択画面を共用するため、施設は2ページとし、保存を要求するのは最後の決定だけ。
class Flow {
  public:
    enum class Page { Closed, First, Second, Stage, Confirm };
    enum class Next { Close, Show, Apply, Invalid };
    struct Rows { std::vector<std::u16string> lines; int cancel=-1; };
    void Begin(const progress::State &state) { state_=state; page_=Page::First; }
    void Close(){page_=Page::Closed;}
    bool Active() const{return page_!=Page::Closed;}
    Page Current() const{return page_;}
    progress::Shop Selected() const{return shop_;}
    unsigned Desired() const{return stage_;}
    Rows Describe() const {
        Rows result;
        auto &lines=result.lines;
        if(page_==Page::First||page_==Page::Second){
            const unsigned first=page_==Page::First?0:4, end=page_==Page::First?4:progress::ShopCount;
            for(unsigned i=first;i<end;++i){
                const auto shop=progress::Shop(i);std::u16string line=ShopName(shop);line+=u":";line+=StageName(shop,progress::Stage(state_,shop));lines.push_back(std::move(line));
            }
            lines.emplace_back(page_==Page::First?u"つづき":u"もどる");
        }else if(page_==Page::Stage){
            const int old=progress::Stage(state_,shop_);
            if(old>=0){
                std::u16string current=u"今:";current+=StageName(shop_,old);lines.push_back(std::move(current));
                for(unsigned n=0;n<progress::Stages(shop_);++n)if(n!=unsigned(old))lines.emplace_back(StageName(shop_,int(n)));
            }
        }else if(page_==Page::Confirm){
            std::u16string next=u"決定:";next+=StageName(shop_,int(stage_));
            lines.emplace_back(u"やめる");lines.push_back(std::move(next));result.cancel=0;return result;
        }else return result;
        result.cancel=int(lines.size());lines.emplace_back(u"やめる");return result;
    }
    Next Decide(int row){
        const auto rows=Describe();
        if(row<0||row==rows.cancel||unsigned(row)>=rows.lines.size()){Close();return Next::Close;}
        if(page_==Page::First||page_==Page::Second){
            const unsigned base=page_==Page::First?0:4, count=page_==Page::First?4:3;
            if(unsigned(row)==count){page_=page_==Page::First?Page::Second:Page::First;return Next::Show;}
            if(unsigned(row)>=count){Close();return Next::Invalid;}
            shop_=progress::Shop(base+unsigned(row));
            if(progress::Stage(state_,shop_)<0){Close();return Next::Invalid;}
            page_=Page::Stage;return Next::Show;
        }
        if(page_==Page::Stage){
            const int old=progress::Stage(state_,shop_);
            if(row==0){Close();return Next::Close;}
            unsigned index=1;
            for(unsigned n=0;n<progress::Stages(shop_);++n)if(n!=unsigned(old)){
                if(index++==unsigned(row)){stage_=n;page_=Page::Confirm;return Next::Show;}
            }
        }
        if(page_==Page::Confirm&&row==1)return Next::Apply;
        Close();return Next::Invalid;
    }
  private:
    static const char16_t *ShopName(progress::Shop shop){
        constexpr const char16_t* names[]{u"まめつぶ",u"うらないの館",u"夢見の館",u"クラブ444",u"博物館2かい",u"美容室",u"くつ店"};
        return names[unsigned(shop)];
    }
    static const char16_t *StageName(progress::Shop shop,int stage){
        if(stage<0||unsigned(stage)>=progress::Stages(shop))return u"不明";
        constexpr const char16_t *nook[]{u"まめつぶ商店",u"コンビニまめつぶ",u"スーパーまめつぶ",u"ホームセンター",u"デパート"};
        if(shop==progress::Shop::Nookling)return nook[stage];
        if(!stage)return u"未完成";
        return progress::Stages(shop)==3&&stage==1?u"こうじ中":u"完成";
    }
    progress::State state_{};
    Page page_=Page::Closed;
    progress::Shop shop_=progress::Shop::Nookling;
    unsigned stage_=0;
};
} // namespace gohan::features::town_street
