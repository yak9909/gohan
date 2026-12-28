#include "game/street_progress.hpp"

namespace gohan::game::street_progress {
namespace {
constexpr std::array<Field, ShopCount> ShopFields{Field::Nook, Field::Fortune, Field::Dream, Field::Club,
                                                Field::Museum, Field::Hair, Field::Shoes};
constexpr std::array<unsigned, ShopCount> Counts{5,2,2,3,2,3,3};
constexpr std::uint32_t Spent[]{0,12000,25000,50000,100000};
constexpr unsigned Days[]{7,10,21,30,0}, LeifStage[]{0,2,2,3,4};
}
unsigned Stages(Shop shop) { return unsigned(shop) < Counts.size() ? Counts[unsigned(shop)] : 0; }
int Stage(const State &state, Shop shop) {
    if (!Stages(shop)) return -1;
    const auto n = state[ShopFields[unsigned(shop)]];
    return n < Stages(shop) ? int(n) : -1;
}
bool Plan::Add(Field f, std::uint64_t n, bool enc) {
    if (count >= edits.size()) return false;
    edits[count++] = {f,n,enc}; return true;
}
Result BuildPlan(const State &state, Shop shop, unsigned stage, Plan &out) {
    out = {};
    const int old = Stage(state, shop);
    if (old < 0 || stage >= Stages(shop)) return Result::Unsupported;
    if (stage == unsigned(old)) return Result::Ok; // 選び直すだけでは工事予定も履歴も変更しない。
    const auto set = [&](Field f, std::uint64_t x, bool enc = false) { return (!enc && state[f] == x) || out.Add(f,x,enc); };
    const auto bits = [&](Field f, unsigned mask) { return set(f,state[f] | mask); };
    bool ok = true;
    switch (shop) {
    case Shop::Nookling: {
        if (state[Field::NookNext] >= 5 || state[Field::Leif] >= 5) return Result::Unsupported;
        const auto leif = LeifStage[stage];
        // 純正の工事期間・次の段階をそろえる。特売の日時や陳列は変更しない。
        ok = set(Field::NookDate,0x7FFFFFFFFFFFFFFFull) && set(Field::NookDays,Days[stage]) &&
             set(Field::NookFirst,stage ? 0u : 15u) && set(Field::NookSpent,Spent[stage],true);
        if (leif != state[Field::Leif]) {
            if (!leif) ok = ok && set(Field::LeifDays,5) && set(Field::LeifWait,30) && set(Field::LeifSpent,0,true);
            else if (leif == 2) ok = ok && set(Field::LeifDays,0) && set(Field::LeifSpent,0,true);
            ok = ok && set(Field::Leif,leif);
        }
        // 開店履歴は純正の各段階のビットを足す。以前の達成の記録は消さない。
        if (stage) ok = ok && bits(Field::History2,stage == 1 ? 0x20 : stage == 2 ? 0x60 : 0xE0);
        if (stage == 4) ok = ok && bits(Field::History3,1);
        if (leif >= 2) ok = ok && bits(Field::History4,2);
        ok = ok && set(Field::NookNext,stage);
        break;
    }
    case Shop::Club:
        ok = set(Field::ClubDays,stage == 1 ? 5u : 0u);
        if (stage == 2) ok = ok && bits(Field::History3,8) ;
        break;
    case Shop::Hair:
        ok = set(Field::HairDays,stage == 1 ? 3u : 0u);
        if (stage == 2) ok = ok && bits(Field::History3,2);
        break;
    case Shop::Shoes:
        ok = set(Field::ShoesDays,stage == 0 ? 10u : stage == 1 ? 3u : 0u) && set(Field::ShoesWait,7);
        if (!stage) ok = ok && set(Field::ShoesSpent,0,true);
        if (stage == 2) ok = ok && bits(Field::History3,4);
        break;
    case Shop::Fortune: if(stage)ok=bits(Field::History3,0x10);break;
    case Shop::Dream: if(stage)ok=bits(Field::History3,0x20);break;
    case Shop::Museum:
        // 展示室を初期化する純正の完了関数は呼ばず、既存の展示を保全する。
        ok=set(Field::MuseumDays,stage?7u:0u);
        if(stage)ok=ok&&bits(Field::History4,4);
        break;
    default: return Result::Unsupported;
    }
    if (!ok || !set(ShopFields[unsigned(shop)],stage)) { out = {}; return Result::Failed; }
    return Result::Ok;
}
bool Materialize(Plan &plan, Encrypt encrypt) {
    // プランは呼び手の一時領域。暗号化後でなければ適用しない。
    if (plan.count > plan.edits.size()) return false;
    for (unsigned i=0;i<plan.count;++i) {
        auto &edit=plan.edits[i];
        if (!edit.encrypt) continue;
        if (!encrypt || !encrypt(std::uint32_t(edit.value),edit.value)) return false;
        edit.encrypt=false;
    }
    return true;
}
Result ApplyWith(const Snapshot &selected,Shop shop,unsigned stage,const Access &access,bool *restored) {
    if(restored)*restored=true;
    Snapshot now;
    if(!access.read(now)||!Same(selected,now))return Result::NotReady;
    Plan plan;const auto result=BuildPlan(now.state,shop,stage,plan);
    if(result!=Result::Ok||!plan.count)return result;
    for(unsigned i=0;i<plan.count;++i)if(!access.writable(now,plan.edits[i].field))return Result::NotReady;
    if(!Materialize(plan,access.encrypt))return Result::Failed;
    Snapshot last;
    if(!access.read(last)||!Same(now,last))return Result::NotReady;
    for(unsigned i=0;i<plan.count;++i)if(!access.writable(last,plan.edits[i].field))return Result::NotReady;
    unsigned attempted=0;
    const auto restore=[&]{
        bool ok=true;
        while(attempted){
            const auto f=plan.edits[--attempted].field;std::uint64_t v=0;
            if(!access.store(last,f,last.state[f])||!access.load(last,f,v)||v!=last.state[f])ok=false;
        }
        if(restored)*restored=ok;
    };
    for(unsigned i=0;i<plan.count;++i){const auto e=plan.edits[i];++attempted;if(!access.store(last,e.field,e.value)){restore();return Result::Failed;}}
    for(unsigned i=0;i<plan.count;++i){
        const auto e=plan.edits[i];std::uint64_t value=0;
        if(!access.load(last,e.field,value)||value!=e.value){restore();return Result::Failed;}
    }
    return Result::Ok;
}
} // namespace gohan::game::street_progress
