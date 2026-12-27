#pragma once
#include <cstdint>
#include <span>

namespace gohan::game::pretendo {
// 掲示板の書き込み 1 件の大きさ。受け取る側の置き場も、ちょうどこの大きさ。
inline constexpr std::uint32_t PostBytes = 0x1AC;
constexpr std::uint32_t SafePostBytes(std::uint32_t received) { return received > PostBytes ? PostBytes : received; }

// 直しと守り。どれも、初めから効かせる。
enum Fix : unsigned { IslandRoom = 1u << 0, FriendRoom = 1u << 1, PrivateChat = 1u << 2, PostGuard = 1u << 3, AllFixes = 15 };

// 個人あてのチャットを乗せる、フレンドへのお知らせ。104〜108 は、ゲームが使わず、受け取っても捨てる。
inline constexpr std::uint32_t PrivateNotice = 108, NoticeUnit = 1000; // 届く時は、種類が 1000 倍になる
inline constexpr std::uint32_t PrivateMark = 0x314E4847;               // gohan が送った印
enum class Letter { NotOurs, ForOther, ForMe };
// 自分の番号が分からない時（0）は、出さない。人あての文を、間違って見せないため。
constexpr Letter Sort(std::uint32_t type, std::uint32_t to, std::uint32_t mark, std::uint32_t me) {
    if (type / NoticeUnit != PrivateNotice || mark != PrivateMark) return Letter::NotOurs;
    return me && to == me ? Letter::ForMe : Letter::ForOther;
}

struct Session { std::uint32_t id, owner; };
// 一覧の中から、相手の部屋を探す。無ければ -1。
constexpr int FindByOwner(std::span<const Session> sessions, std::uint32_t owner) {
    if (!owner) return -1; // 0 は「持ち主が無い」の印
    for (std::size_t i = 0; i < sessions.size(); ++i) if (sessions[i].owner == owner) return int(i);
    return -1;
}
} // namespace gohan::game::pretendo
