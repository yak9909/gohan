#pragma once
#include "game/patch_set.hpp"
#include "game/unlock_machine_boat_owner.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::street_progress {
enum class Shop : unsigned { Nookling, Fortune, Dream, Club, Museum, Hair, Shoes, Count };
constexpr unsigned ShopCount = unsigned(Shop::Count);
// 保存欄は独立した幅で扱い、店の品・公共事業・町全体をコピーしない。
enum class Field : unsigned {
    Nook, NookNext, NookSpent, NookDays, NookFirst, NookDate,
    Leif, LeifDays, LeifWait, LeifSpent,
    Fortune, Dream, Club, ClubDays, Museum, MuseumDays, Hair, HairDays, Shoes, ShoesDays, ShoesWait, ShoesSpent,
    History2, History3, History4, Count
};
struct FieldDesc { unsigned offset, width; };
inline constexpr std::array<FieldDesc, unsigned(Field::Count)> Fields{{
    {0x62264,1}, {0x62265,1}, {0x62268,8}, {0x62260,4}, {0x622E8,4}, {0x62250,8},
    {0x666F4,1}, {0x666E4,4}, {0x666E8,4}, {0x666EC,8},
    {0x6ADA4,1}, {0x6ADA2,1}, {0x6AD82,1}, {0x6AD83,1}, {0x6ACBC,1}, {0x6ACCD,1}, {0x6ADB4,1}, {0x6ADB0,4},
    {0x6682C,1}, {0x6681C,4}, {0x66820,4}, {0x66824,8},
    {0x621D1,1}, {0x621D2,1}, {0x621D3,1}
}};
struct State {
    std::array<std::uint64_t, Fields.size()> values{};
    std::uint64_t operator[](Field f) const { return values[unsigned(f)]; }
    std::uint64_t &operator[](Field f) { return values[unsigned(f)]; }
    bool operator==(const State &) const = default;
};
struct Snapshot {
    std::uintptr_t garden = 0, player = 0, scene = 0, actor = 0;
    std::uint16_t player_id = 0, town_id = 0;
    State state{};
    std::uintptr_t net = 0;
    bool operator==(const Snapshot &) const = default;
};
unsigned Stages(Shop shop);
int Stage(const State &state, Shop shop); // 不明な状態は -1
struct Edit { Field field; std::uint64_t value; bool encrypt = false; };
struct Plan {
    std::array<Edit, 16> edits{};
    unsigned count = 0;
    bool Add(Field, std::uint64_t, bool encrypt = false);
};
Result BuildPlan(const State &, Shop, unsigned stage, Plan &);
// 全暗号値を保存欄とは別の場所で作る。1つでも失敗すれば保存欄には触れない。
using Encrypt = bool (*)(std::uint32_t, std::uint64_t &);
bool Materialize(Plan &, Encrypt);
// 決定時の同一性と値の再照合を共通化する。
inline bool Same(const Snapshot &first, const Snapshot &current) {
    return first.garden && first.player && first.scene && first.actor && first.player_id && first.town_id && first == current;
}
// フレーム内の検証と限定書き込み。PC では同じ入口に代役を結んで試す。
struct Access {
    bool (*read)(Snapshot &);
    bool (*writable)(const Snapshot &,Field);
    bool (*store)(const Snapshot &,Field,std::uint64_t);
    bool (*load)(const Snapshot &,Field,std::uint64_t &);
    Encrypt encrypt;
};
Result ApplyWith(const Snapshot &,Shop,unsigned stage,const Access &,bool *restored=nullptr);
bool Wire();
void Shutdown();
bool Read(Snapshot &, save_unlock::Refusal *why = nullptr);
Result Apply(const Snapshot &, Shop, unsigned stage,bool *restored=nullptr);
} // namespace gohan::game::street_progress
