#pragma once
#include <cstdint>
#include <span>

namespace gohan::game::pretendo {
// 掲示板の書き込み 1 件の大きさ。受け取る側の置き場も、ちょうどこの大きさ。
inline constexpr std::uint32_t PostBytes = 0x1AC;
constexpr std::uint32_t SafePostBytes(std::uint32_t received) { return received > PostBytes ? PostBytes : received; }

struct Session { std::uint32_t id, owner; };
// 一覧の中から、相手の部屋を探す。無ければ -1。
constexpr int FindByOwner(std::span<const Session> sessions, std::uint32_t owner) {
    if (!owner) return -1; // 0 は「持ち主が無い」の印
    for (std::size_t i = 0; i < sessions.size(); ++i) if (sessions[i].owner == owner) return int(i);
    return -1;
}
} // namespace gohan::game::pretendo
