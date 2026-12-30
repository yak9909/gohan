#pragma once
#include "game/patch_set.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::unlock_book {
enum class Kind : unsigned { Insects, Fish, Seafood, All };
struct Identity {
    std::uintptr_t garden = 0, save = 0, scene = 0, actor = 0, net = 0;
    std::uint16_t player_id = 0, town_id = 0;
    unsigned slot = 4;
    bool Valid() const { return garden && save && scene && actor && net && player_id && town_id && slot < 4; }
    bool operator==(const Identity &) const = default;
};

struct Category {
    unsigned first, count, size_first;
};
inline constexpr Category Categories[] = {{0x228E, 72, 0}, {0x22E1, 72, 72}, {0x232D, 30, 144}};
inline constexpr unsigned FirstWord = (Categories[0].first - 0x2000) / 32;
inline constexpr unsigned WordCount = (0x234A - 0x2000) / 32 - FirstWord + 1;
inline constexpr unsigned SizeCount = 174;
inline constexpr unsigned MaxSize = 0x3FFF;
using Sizes = std::array<std::uint16_t, SizeCount>;
struct Record {
    std::array<std::uint32_t, WordCount> bits{};
    Sizes sizes{};
    bool operator==(const Record &) const = default;
};
constexpr bool Selected(Kind kind, unsigned c) {
    return kind == Kind::All || unsigned(kind) == c;
}
constexpr unsigned Word(unsigned id) { return (id - 0x2000) / 32 - FirstWord; }
constexpr std::uint32_t Mask(unsigned id) { return 1u << ((id - 0x2000) % 32); }

// 対象外の登録ビットとサイズには触れない。登録済みで有効な最大サイズは維持する。
// 未記録だけ、純正の種別基準値で補う。不正なサイズは黙って実績にしない。
inline Result Change(const Identity &selected, const Identity &current, Record &record,
                     const Sizes &defaults, Kind kind, bool fill) {
    if (!selected.Valid() || current != selected) return Result::NotReady;
    if (unsigned(kind) > unsigned(Kind::All)) return Result::Unsupported;
    if (fill) {
        for (unsigned c = 0; c < std::size(Categories); ++c) {
            if (!Selected(kind, c)) continue;
            const auto range = Categories[c];
            for (unsigned i = 0; i < range.count; ++i) {
                const unsigned index = range.size_first + i;
                if (record.sizes[index] > MaxSize || !defaults[index] || defaults[index] > MaxSize)
                    return Result::Failed;
            }
        }
    }
    for (unsigned c = 0; c < std::size(Categories); ++c) {
        if (!Selected(kind, c)) continue;
        const auto range = Categories[c];
        for (unsigned i = 0; i < range.count; ++i) {
            const unsigned id = range.first + i, index = range.size_first + i;
            auto &word = record.bits[Word(id)];
            if (fill) {
                if (!record.sizes[index]) record.sizes[index] = defaults[index];
                word |= Mask(id);
            } else {
                word &= ~Mask(id);
                record.sizes[index] = 0;
            }
        }
    }
    return Result::Ok;
}
// 書込後に異なる値を見つけた場合、まだ自分が書いたままの値だけを戻す。
// 共有語の他ビットの変化は引き継ぐ。本人と書込先の再照合は呼出側。
inline Record Rollback(const Record &old, const Record &next, const Record &observed) {
    auto reverted = observed;
    for (unsigned i = 0; i < WordCount; ++i) {
        const auto changed = old.bits[i] ^ next.bits[i];
        if ((observed.bits[i] & changed) == (next.bits[i] & changed))
            reverted.bits[i] = (observed.bits[i] & ~changed) | (old.bits[i] & changed);
    }
    for (unsigned i = 0; i < SizeCount; ++i)
        if (old.sizes[i] != next.sizes[i] && observed.sizes[i] == next.sizes[i])
            reverted.sizes[i] = old.sizes[i];
    return reverted;
}
// Capture と Apply はゲームフレームからのみ呼ぶ。
bool Wire();
void Shutdown();
bool Capture(Identity &out);
Result Apply(const Identity &selected, Kind kind, bool fill);
} // namespace gohan::game::unlock_book
