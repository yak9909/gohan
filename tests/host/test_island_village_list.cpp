#include "game/island_village_list_model.hpp"
#include <cassert>
#include <cstdio>
#include <string_view>

namespace model=gohan::game::island_village_list::detail;
namespace shared=gohan::game::island_sessions;
int main() {
    assert(model::StationCodeAccess(true,false,true)); // 駅の実測値
    assert(model::StationCodeAccess(true,true,false));
    assert(!model::StationCodeAccess(true,false,false));
    assert(!model::StationCodeAccess(false,false,true));
    assert(!model::StationCodeAccess(false,true,true));
    // 村の画面管理者と、同時にプロセス表に存在する別個体を区別する。
    assert(model::CanParentMenu(533,1,0));
    assert(!model::CanParentMenu(524,1,0));
    assert(!model::CanParentMenu(533,2,0));
    assert(!model::CanParentMenu(533,1,1));
    using model::LoadResult;
    assert(model::AfterLoad(0,0,0,0)==LoadResult::Waiting);
    assert(model::AfterLoad(1,0,0,0)==LoadResult::Waiting);
    assert(model::AfterLoad(2,0,0,0)==LoadResult::Waiting);
    assert(model::AfterLoad(3,0,0,0)==LoadResult::RelocationError);
    assert(model::AfterLoad(3,0xB00000,0xB00180,0)==LoadResult::RelocationError);
    assert(model::AfterLoad(3,0xB00000,0xB00180,0xB02180)==LoadResult::RelocationError);
    assert(model::AfterLoad(3,0xB00000,0xB00180,0xB00180)==LoadResult::Ready);
    for (unsigned file=4;file<=6;++file)
        assert(model::AfterLoad(file,0xB00000,0xB00180,0xB00180)==LoadResult::FileError);
    for (unsigned open=0;open<5;++open) {
        assert(model::WaitForNative(true,true,open));
        assert(model::WaitForNative(true,false,open)==(open!=1));
        assert(!model::WaitForNative(false,true,open));
    }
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
        assert(model::Decide(true,true,false,false,false)==model::Action::Browse);
    }
    assert(model::Decide(true,true,true,false,false)==model::Action::Close);
    assert(model::Decide(true,true,false,true,false)==model::Action::Close);
    assert(model::Decide(true,false,true,false,false)==model::Action::Draw); // 入場途中は閉動作を待つ
    assert(model::Decide(false,true,false,true,false)==model::Action::Destroy);
    assert(model::Decide(true,true,false,false,true)==model::Action::Destroy);
    // 一覧の行を押しても結果は出ない。詳細に入場し、前の入力を離してから別の決定が必要。
    model::Ticket ticket;
    model::Confirmation event;
    shared::Session response{};
    assert(!ticket.Select(rows,-1) && !ticket.Select(rows,18) && !ticket.Select(rows,0)); // source[0].id=0
    assert(ticket.Select(rows,1) && !ticket.Select(rows,4));
    assert(ticket.phase==model::TicketPhase::Entering && !event.Take(response));
    assert(ticket.Input(true,false,false,1,false)==model::TicketAction::Wait);
    auto names=model::MakeTicket(ticket.chosen);
    assert(std::u16string_view(names.title.data())==u"ID: A0B0C001");
    assert(std::u16string_view(names.population.data())==u"1/4" && names.canJoin);
    assert(model::NamesUnavailable==u"参加前は名前不明");
    ticket.Entered();
    assert(ticket.Input(false,false,true,1,false)==model::TicketAction::Wait);
    assert(ticket.Input(true,false,false,1,false)==model::TicketAction::Arm); // 前画面から残る決定旗を捨てる
    assert(ticket.Input(true,false,false,77,false)==model::TicketAction::Wait);
    assert(ticket.Input(false,true,true,1,false)==model::TicketAction::Cancel); // B優先
    assert(!ticket.Departed(response) && ticket.phase==model::TicketPhase::List);
    // 別の行を選び直す。前の行の選択や決定を持ち越さない。
    assert(ticket.Select(rows,4));
    assert(ticket.chosen.id==0xA0B0C004 && !shared::CanJoin(ticket.chosen)); // 満員
    ticket.Entered(); assert(ticket.Input(true,false,false,-1,false)==model::TicketAction::Arm);
    assert(ticket.Input(false,false,true,1,false)==model::TicketAction::Cancel);
    assert(!ticket.Departed(response));
    assert(ticket.Select(rows,2)); // 受付不可
    ticket.Entered(); assert(ticket.Input(true,false,false,-1,false)==model::TicketAction::Arm);
    assert(ticket.Input(false,false,true,1,false)==model::TicketAction::Cancel && !ticket.Departed(response));
    assert(ticket.Select(rows,7)); // 2/4 受付中
    ticket.Entered(); assert(ticket.Input(true,false,false,-1,false)==model::TicketAction::Arm);
    assert(ticket.Input(false,false,true,0,false)==model::TicketAction::Cancel && !ticket.Departed(response));
    assert(ticket.Select(rows,7)); ticket.Entered(); assert(ticket.Input(true,false,false,-1,false)==model::TicketAction::Arm);
    assert(ticket.Input(true,false,false,1,false)==model::TicketAction::Wait); // 明示入力なしの古い決定旗
    assert(ticket.Input(false,false,true,-1,false)==model::TicketAction::Wait); // ボタン決定アニメ中
    assert(ticket.Input(true,false,false,1,false)==model::TicketAction::Confirm);
    assert(!event.Take(response) && ticket.Input(false,false,true,1,false)==model::TicketAction::Wait);
    assert(ticket.Departed(response) && response.id==0xA0B0C007);
    event.Publish(response); event.Publish(rows.values[1]); // 一件の決定だけ
    shared::Session taken{};
    assert(event.Take(taken) && taken.id==0xA0B0C007 && !event.Take(taken));
    // 退場途中で取消、画面交代、終了を受けた場合は明示イベントなし。
    assert(ticket.Select(rows,7)); ticket.Entered(); assert(ticket.Input(true,false,false,-1,false)==model::TicketAction::Arm);
    assert(ticket.Input(false,false,true,1,false)==model::TicketAction::Confirm); ticket.Invalidate();
    assert(!ticket.Departed(response));
    assert(ticket.Select(rows,1)); ticket.Entered();
    assert(ticket.Input(false,false,true,1,true)==model::TicketAction::Cancel && !ticket.Departed(response));
    event.Publish(rows.values[1]); event.Clear(); assert(!event.Take(taken));
    event.Publish({0x1234,1,0,shared::Reception::Open}); assert(!event.Take(taken));
    event.Publish({0x1234,1,4,shared::Reception::Unknown}); assert(!event.Take(taken));
    // 一覧まで退場してからイベント公開。所有中、別画面、強制破棄、取消、停止では出さない。
    constexpr std::uint32_t noSelection=0xFFFFFFFFu;
    assert(model::ConfirmRetired(true,true,true,false,false,false,0,noSelection));
    assert(!model::ConfirmRetired(false,true,true,false,false,false,0,noSelection));
    assert(!model::ConfirmRetired(true,false,true,false,false,false,0,noSelection));
    assert(!model::ConfirmRetired(true,true,false,false,false,false,0,noSelection));
    assert(!model::ConfirmRetired(true,true,true,true,false,false,0,noSelection));
    assert(!model::ConfirmRetired(true,true,true,false,true,false,0,noSelection));
    assert(!model::ConfirmRetired(true,true,true,false,false,true,0,noSelection));
    assert(!model::ConfirmRetired(true,true,true,false,false,false,1,noSelection));
    assert(!model::ConfirmRetired(true,true,true,false,false,false,0,4));
    model::Confirmation pending;
    pending.Publish(rows.values[7]);
    assert(!event.Take(taken)); // まだ一覧の退場完了を観測していない
    pending.Clear(); // 退場途中の取消・強制破棄
    assert(!pending.Take(taken) && !event.Take(taken));
    const model::Identity current{0x8000000,0x444}, reused{current.actor,0x844};
    assert(model::ProcessSlot(0x444)==0x244 && model::ProcessSlot(0x888)==0x288);
    assert(model::RestoreSlot(current,current,0x1234,0x1234));
    assert(!model::RestoreSlot(current,reused,0x1234,0x1234));
    assert(!model::RestoreSlot(current,current,0x5678,0x1234));
    assert(!model::RestoreSlot(current,{},0x1234,0x1234));
    std::puts("island village list: rows/ticket/confirmation/identity OK");
}
