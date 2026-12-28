#pragma once
#include "game/island_identity.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace gohan::features::island_sessions::player_search::detail {
using game::island_identity::PlayerId;
using game::island_sessions::Session;
inline constexpr unsigned MaxRooms=4;
inline constexpr std::uint32_t Interval=5000, StableTime=3000, ObserveTimeout=20000;
struct Plan {
    PlayerId target=0;
    std::array<std::uint32_t,MaxRooms> rooms{};
    unsigned count=0, cursor=0;
    bool Add(std::uint32_t id) {
        if (!id || count>=rooms.size()) return false;
        for (unsigned i=0;i<count;++i) if (rooms[i]==id) return false;
        rooms[count++]=id; return true;
    }
    std::uint32_t Current() const { return count && cursor<count ? rooms[cursor] : 0; }
    void Next() { if (count) cursor=(cursor+1)%count; }
};
enum class Entry { Target, Room, More, Confirm, Cancel };
enum class Edit { Changed, Invalid, Confirm, Cancel };
struct Editor {
    Plan plan{};
    Entry entry=Entry::Target;
    Edit Decide(int row, PlayerId) {
        if (entry!=Entry::More) return Edit::Invalid;
        const bool canAdd=plan.count<MaxRooms;
        if (canAdd && row==0) { entry=Entry::Room; return Edit::Changed; }
        if (row==int(canAdd)) { entry=Entry::Confirm; return Edit::Confirm; }
        return Edit::Cancel;
    }
    Edit Submit(std::uint32_t value, PlayerId self) {
        if (entry==Entry::Target) {
            if (!game::island_identity::ValidPlayerId(value) || value==self) return Edit::Invalid;
            plan.target=value; entry=Entry::Room;
        } else if (entry==Entry::Room && plan.Add(value)) entry=Entry::More;
        else return Edit::Invalid;
        return Edit::Changed;
    }
};
// 選択はユーザーの明示IDだけ。重複・満員・受付不明を拒否。
inline bool Select(const Plan &plan, std::span<const Session> rows, Session &out) {
    out={};
    if (!plan.Current() || rows.size()>game::island_sessions::MaxSessions) return false;
    bool found=false;
    for (const auto &row: rows) {
        if (row.id!=plan.Current()) continue;
        if (found || !game::island_sessions::CanJoin(row)) { out={}; return false; }
        out=row; found=true;
    }
    return found;
}
enum class Evidence { Waiting, Match, NotFound };
struct Sample {
    std::uint32_t session=0;
    unsigned own=4, eligible=0, ready=0;
    bool complete=false;
    std::array<PlayerId,4> ids{};
    bool operator==(const Sample&) const = default;
};
struct MatchWatch {
    Sample before{};
    std::uint32_t since=0;
    bool stable=false;
    void Reset() { *this={}; }
    Evidence Read(const Plan &plan, const Sample &s, std::uint32_t now) {
        if (!plan.Current() || s.session!=plan.Current() || s.own>=4 ||
            s.eligible>15 || s.ready>15 || !(s.eligible&(1u<<s.own))) {
            Reset(); return Evidence::Waiting;
        }
        for (unsigned i=0;i<4;++i)
            if (i!=s.own && (s.eligible&s.ready&(1u<<i)) &&
                plan.target && s.ids[i]==plan.target) return Evidence::Match;
        // 受信済み全員が同じ構成で安定した時しか「不一致」にしない。
        if (!s.complete || s.ready!=s.eligible) { Reset(); return Evidence::Waiting; }
        for (unsigned i=0;i<4;++i)
            if ((s.eligible&(1u<<i)) && !game::island_identity::ValidPlayerId(s.ids[i])) {
                Reset(); return Evidence::Waiting;
            }
        if (!stable || before!=s) { before=s; since=now; stable=true; return Evidence::Waiting; }
        return now-since>=StableTime ? Evidence::NotFound : Evidence::Waiting;
    }
};
}
