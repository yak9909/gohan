#pragma once
#include "game/patch_set.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::unlock_songs {
inline constexpr unsigned SongCount = 91;
using Flags = std::array<std::uint32_t, 3>;
inline constexpr Flags Masks{0xFFFFFFFFu, 0xFFFFFFFFu, 0x07FFFFFFu};
constexpr bool Registered(const Flags &flags, unsigned index) {
    return index < SongCount && (flags[index / 32] & (1u << (index % 32)));
}
constexpr Flags All(Flags flags, bool registered) {
    for (unsigned i = 0; i < flags.size(); ++i)
        flags[i] = registered ? flags[i] | Masks[i] : flags[i] & ~Masks[i];
    return flags;
}

// 確認を開いた時の本人・場面・登録状態。確定前に別の住人や場面へ変わったら無効。
struct Owner {
    std::uintptr_t garden = 0, player = 0, net = 0, scene = 0, actor = 0;
    unsigned slot = 4;
    std::uint16_t playerId = 0, townId = 0;
    Flags flags{};
    explicit constexpr operator bool() const {
        return garden && player && net && scene && actor && slot < 4 && playerId && townId;
    }
    constexpr bool SameIdentity(const Owner &other) const {
        return *this && other && garden == other.garden && player == other.player && net == other.net &&
            scene == other.scene && actor == other.actor && slot == other.slot &&
            playerId == other.playerId && townId == other.townId;
    }
    bool operator==(const Owner &) const = default;
};
struct Access {
    Owner (*read)();
    // 書込側でも本人と直前の値の一致を検査する。他欄を変更しない。
    bool (*write)(const Owner &, const Flags &);
};
inline Result ApplyWith(const Owner &confirmed, bool registered, const Access &access) {
    if (!confirmed || !access.read || !access.write) return Result::NotReady;
    const auto current = access.read();
    if (current != confirmed) return Result::NotReady;
    const auto next = All(current.flags, registered);
    if (next == current.flags) return Result::Ok;
    if (!access.write(current, next)) return Result::Failed;
    const auto after = access.read();
    if (!after.SameIdentity(current)) return Result::Failed;
    if (after.flags == next) return Result::Ok;
    // 書込みの結果が一致しなければ、同じ本人の時だけ直前の値へ戻す。
    if ((after.flags[2] & ~Masks[2]) == (current.flags[2] & ~Masks[2]))
        access.write(after, current.flags);
    return Result::Failed;
}
bool Wire();
void Shutdown();
Owner Capture();
Result SetAll(const Owner &confirmed, bool registered);
} // namespace gohan::game::unlock_songs
