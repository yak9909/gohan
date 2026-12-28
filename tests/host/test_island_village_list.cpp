#include "game/island_village_list_model.hpp"
#include <cassert>
#include <cstdio>
#include <string_view>

namespace model=gohan::game::island_village_list::detail;
namespace shared=gohan::game::island_sessions;
int main() {
    model::Rows rows;
    std::array<shared::Session,shared::MaxSessions> source{};
    for (unsigned i=0;i<source.size();++i)
        source[i]={0xA0B0C000u+i,std::uint8_t(i%5),4,shared::Reception(i%3)};
    assert(rows.Set(source) && rows.count==source.size() && !rows.Set(source));
    source[0].id=0;
    assert(rows.values[0].id==0xA0B0C000);
    const auto first=model::MakeRow(rows.values[0]), second=model::MakeRow(rows.values[1]), third=model::MakeRow(rows.values[2]);
    assert(std::u16string_view(first.id.data())==u"A0B0C000");
    assert(std::u16string_view(first.population.data())==u"0/4 不明");
    assert(std::u16string_view(second.population.data())==u"1/4 受付中");
    assert(std::u16string_view(third.population.data())==u"2/4 不可");
    const auto high=model::MakeRow({0xFFFFFFFFu,255,255,shared::Reception::Unknown});
    assert(std::u16string_view(high.id.data())==u"FFFFFFFF");
    assert(std::u16string_view(high.population.data())==u"255/255 不明" && high.people==4);
    const auto unc=model::MakeRow({1,2,0,shared::Reception::Unknown});
    assert(std::u16string_view(unc.id.data())==u"00000001" && std::u16string_view(unc.population.data())==u"2/? 不明");
    for (unsigned i=0;i<rows.count;++i) {
        auto r=model::MakeRow(rows.values[i]);
        assert(!r.id.back() && !r.population.back());
    }
    rows.Clear();
    assert(!rows.Set({}));
    std::array<shared::Session,shared::MaxSessions+1> excess{};
    assert(!rows.Set(excess) && rows.Set(source));
    // 閲覧中にスクロールや項目選択が起きても、閲覧または純正の退場にしか遷移させない。
    for (unsigned i=0;i<18;++i) {
        (void)model::MakeRow(rows.values[i]);
        assert(model::Decide(true,true,false,false,false)==model::Action::ReadOnly);
    }
    assert(model::Decide(true,true,true,false,false)==model::Action::Close);
    assert(model::Decide(true,true,false,true,false)==model::Action::Close);
    assert(model::Decide(true,false,true,false,false)==model::Action::Draw); // 入場途中は閉動作を待つ
    assert(model::Decide(false,true,false,true,false)==model::Action::Destroy);
    assert(model::Decide(true,true,false,false,true)==model::Action::Destroy);
    const model::Identity current{0x8000000,0x444}, reused{current.actor,0x844};
    assert(model::ProcessSlot(0x444)==0x244 && model::ProcessSlot(0x888)==0x288);
    assert(model::RestoreSlot(current,current,0x1234,0x1234));
    assert(!model::RestoreSlot(current,reused,0x1234,0x1234));
    assert(!model::RestoreSlot(current,current,0x5678,0x1234));
    assert(!model::RestoreSlot(current,{},0x1234,0x1234));
    std::puts("island village list: rows/read-only/identity OK");
}
