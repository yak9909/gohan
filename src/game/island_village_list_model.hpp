#pragma once
#include "game/island_village_list.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace gohan::game::island_village_list {
namespace detail {
// 実機では駅の AliasCode が svcQueryMemory で読み取り専用と報告される。
constexpr bool StationCodeAccess(bool readable, bool executable, bool aliasCode) {
    return readable && (executable || aliasCode);
}
// BsMenuMgr 本体のプロファイルと純正の子画面生成条件。
constexpr bool CanParentMenu(unsigned profile, unsigned phase, unsigned destroying) {
    return profile==533 && phase!=2 && !destroying;
}
// FileRes の完了通知と CRO の実体を区別する。3 は読み込み完了、
// 4/5 は失敗、6 は解除中。CROのtextと取り込み先の一致が別途必要。
enum class LoadResult { Waiting, FileError, RelocationError, Ready };
constexpr LoadResult AfterLoad(unsigned file, std::uintptr_t header,
                               std::uintptr_t text, std::uintptr_t importedText) {
    if (file<3) return LoadResult::Waiting;
    if (file!=3) return LoadResult::FileError;
    return header && text && text==importedText ? LoadResult::Ready : LoadResult::RelocationError;
}
// プロセス表の消失だけでは画面管理の退場完了にならない。
constexpr bool WaitForNative(bool ownMenu, bool head, unsigned menuOpen) {
    return ownMenu && (head || menuOpen!=1);
}
// ゲームの一覧が保持する文字列の末尾に合わせた値の準備。
// ネットワークの一覧や個人名を複製せず、表示に必要な数値だけ持つ。
struct Row {
    std::array<char16_t, 22> id{};
    std::array<char16_t, 20> population{};
    std::uint8_t people = 0;
};
constexpr Row MakeRow(island_sessions::Session session) {
    Row row;
    const auto text = island_sessions::Format(session);
    std::copy(text.id.begin(), text.id.end(), row.id.begin());
    std::size_t n = 0;
    for (auto c : text.population) {
        if (!c) break;
        row.population[n++] = c;
    }
    row.population[n++] = u' ';
    for (auto c : text.reception) {
        if (!c) break;
        row.population[n++] = c;
    }
    row.people = std::min<std::uint8_t>(session.players, 4);
    return row;
}
struct Rows {
    std::array<island_sessions::Session, island_sessions::MaxSessions> values{};
    std::size_t count = 0;
    bool initialized = false;
    bool Set(std::span<const island_sessions::Session> source) {
        if (initialized || source.size() > values.size()) return false;
        std::copy(source.begin(), source.end(), values.begin());
        count = source.size(); initialized = true;
        return true;
    }
    bool Replace(std::span<const island_sessions::Session> source) {
        if (!initialized || source.size()>values.size()) return false;
        // 取得順が変わっても、消えなかったIDは前と同じ並びを保つ。
        Rows next;
        std::array<bool,island_sessions::MaxSessions> used{};
        for (std::size_t i=0;i<source.size();++i) {
            if (!source[i].id) return false;
            for (std::size_t j=0;j<i;++j) if (source[j].id==source[i].id) return false;
        }
        for (std::size_t i=0;i<count;++i)
            for (std::size_t j=0;j<source.size();++j)
                if (!used[j] && values[i].id==source[j].id) {
                    next.values[next.count++]=source[j]; used[j]=true; break;
                }
        for (std::size_t j=0;j<source.size();++j)
            if (!used[j]) next.values[next.count++]=source[j];
        next.initialized=true;
        *this=next; return true;
    }
    void Clear() { *this = {}; }
};

struct Identity {
    std::uintptr_t actor = 0;
    std::uint32_t serial = 0;
    bool operator==(const Identity &) const = default;
};
constexpr bool Same(Identity a, Identity b) { return a.actor && a == b; }
constexpr bool RestoreSlot(Identity saved, Identity live, std::uintptr_t current, std::uintptr_t plugin) {
    return Same(saved,live) && current==plugin;
}
constexpr unsigned ProcessSlot(std::uint32_t serial) {
    const auto low = serial & 0x3ffu;
    return serial >= 0x400 && low < 0x200 ? low + 0x200 : low;
}

// 親へ結果を渡すのは、一覧とは別の確認操作を通った時だけ。
enum class Action { Draw, Browse, Close, Destroy };
constexpr Action Decide(bool same, bool wait, bool cancel, bool close_button, bool failed) {
    if (!same || failed) return Action::Destroy;
    if (!wait) return Action::Draw;
    return cancel || close_button ? Action::Close : Action::Browse;
}
struct TicketText {
    std::array<char16_t,13> title{};
    std::array<char16_t,8> population{};
    std::array<char16_t,4> reception{};
    bool canJoin = false;
};
constexpr TicketText MakeTicket(island_sessions::Session session) {
    TicketText ticket;
    const auto text = island_sessions::Format(session);
    std::copy_n(u"ID: ",4,ticket.title.begin());
    std::copy(text.id.begin(),text.id.end(),ticket.title.begin()+4);
    ticket.population=text.population;
    ticket.reception=text.reception;
    ticket.canJoin=island_sessions::CanJoin(session);
    return ticket;
}
inline constexpr std::u16string_view NamesUnavailable = u"参加前は名前不明";
enum class TicketPhase { List, Entering, Detail, Leaving };
enum class TicketAction { Wait, Arm, Cancel, Confirm };
struct Ticket {
    island_sessions::Session chosen{};
    TicketPhase phase = TicketPhase::List;
    bool armed = false, confirm = false, gesture = false;
    bool Select(const Rows &rows, int index) {
        if (phase != TicketPhase::List || index < 0 || std::size_t(index) >= rows.count || std::size_t(index) >= rows.values.size() || !rows.values[index].id) return false;
        chosen=rows.values[index]; phase=TicketPhase::Entering; armed=confirm=gesture=false;
        return true;
    }
    void Entered() { if (phase==TicketPhase::Entering) phase=TicketPhase::Detail; }
    TicketAction Input(bool neutral, bool freshB, bool confirmGesture, int nativeIndex, bool cancelAll) {
        if (phase!=TicketPhase::Detail) return TicketAction::Wait;
        if (cancelAll) { Close(false); return TicketAction::Cancel; }
        if (!armed) {
            if (!neutral) return TicketAction::Wait;
            armed=true; return TicketAction::Arm; // 一覧の決定旗を持ち越さない
        }
        if (freshB || nativeIndex==0 || (nativeIndex==1 && !island_sessions::CanJoin(chosen))) {
            Close(false); return TicketAction::Cancel;
        }
        if (confirmGesture) gesture=true;
        // 接続先の決定旗だけでなく、このチケットに入ってからのAまたはタッチが必要。
        if (nativeIndex==1 && gesture && island_sessions::CanJoin(chosen)) {
            Close(true); return TicketAction::Confirm;
        }
        if (nativeIndex>=0) gesture=false;
        return TicketAction::Wait;
    }
    void Close(bool yes) { phase=TicketPhase::Leaving; armed=false; confirm=yes; }
    void Invalidate() { confirm=false; }
    bool Departed(island_sessions::Session &out) {
        if (phase!=TicketPhase::Leaving) return false;
        const bool yes=confirm && island_sessions::CanJoin(chosen);
        if (yes) out=chosen;
        *this={};
        return yes;
    }
};
constexpr bool ConfirmRetired(bool ownerGone, bool nativeGone, bool closing, bool cancel, bool failed,
                              bool stopping, unsigned nativeResult, std::uint32_t nativeSelection) {
    return ownerGone && nativeGone && closing && !cancel && !failed && !stopping && nativeResult==0 && nativeSelection==0xFFFFFFFFu;
}
// ボタンのnative決定と明示タッチを一致させる。Aの共通キーや前画面の残留決定だけで新規/検索しない。
enum class Footer { None, Close, New, Search };
struct FooterInput {
    Footer target=Footer::None;
    bool held=false;
    void Reset(bool touching) { target=Footer::None; held=touching; }
    void Touch(bool touching, int x, int y) {
        if (touching && !held) {
            target=Footer::None;
            if (y>=205 && y<240) {
                if (x>=118 && x<202) target=Footer::New;
                if (x>=217 && x<301) target=Footer::Search;
            }
        }
        held=touching;
    }
    Footer Decide(bool cancel, bool accepting, bool refreshing, int common, int extra) const {
        if (cancel || (accepting && common==0)) return Footer::Close;
        if (!accepting || refreshing) return Footer::None;
        if (target==Footer::New && common==1) return Footer::New;
        if (target==Footer::Search && extra==1) return Footer::Search;
        return Footer::None;
    }
};
constexpr bool CanRefresh(bool owned, bool browsing, bool accepting, bool neutral, bool noSelection, bool noDecision) {
    return owned && browsing && accepting && neutral && noSelection && noDecision;
}
struct Confirmation {
    island_sessions::Session value{};
    bool valid = false;
    void Publish(island_sessions::Session session) { if (island_sessions::CanJoin(session) && !valid) { value=session; valid=true; } }
    void Clear() { *this={}; }
    bool Take(island_sessions::Session &session) {
        if (!valid) return false;
        session=value; Clear(); return true;
    }
};
} // namespace detail
} // namespace gohan::game::island_village_list
