#pragma once
#include "game/island_identity.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace gohan::features::island_sessions::player_search::detail {
using game::island_identity::PlayerId;
using game::island_sessions::Session;
inline constexpr unsigned MaxRooms=game::island_sessions::MaxSessions;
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
    void Next() { if (cursor<count) ++cursor; }
};
struct Editor {
    Plan plan{};
    bool Submit(PlayerId value, PlayerId self) {
        if (!game::island_identity::ValidPlayerId(value) || value==self) return false;
        plan.target=value; return true;
    }
};
// 一巡ごとに一覧の順番を取り直す。入室前には最新の行で受付と空きを再確認する。
inline bool Select(Plan &plan, std::span<const Session> rows, Session &out) {
    out={};
    if (!plan.target || rows.size()>MaxRooms) return false;
    if (!plan.Current()) {
        plan.count=plan.cursor=0;
        for (const auto &r:rows)
            if (game::island_sessions::CanJoin(r)) plan.Add(r.id);
    }
    while (plan.Current()) {
        unsigned matches=0;
        for (const auto &r:rows)
            if (r.id==plan.Current()) { ++matches; out=r; }
        if (matches==1 && game::island_sessions::CanJoin(out)) return true;
        out={}; plan.Next();
    }
    return false;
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
