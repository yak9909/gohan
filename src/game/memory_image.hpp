#pragma once
#include "core/crash_report.hpp"
#include <cstddef>
#include <cstdint>

// 止まった時に残す、メモリの写しのファイルの形。ゲームにも OS にも触らず、PC で試験する。
// 頭（Header）→ 領域の表（Part を count 個）→ 領域の中身を、表の順に続けて。
namespace gohan::game::memory_image {
namespace crash = core::crash;
struct Part { std::uint32_t address, size, offset, permissions; };
struct Header {
    char magic[8];          // 全部書けた後に入れる。途中で止まった物は 0 のまま
    std::uint32_t version, count, total, reserved;
    char record[40];        // 一緒に残した文字の記録の名前
};
static_assert(sizeof(Header) == 64 && sizeof(Part) == 16);
inline constexpr char Magic[8] = {'G', 'O', 'H', 'A', 'N', 'M', 'E', 'M'};
inline constexpr unsigned MaxParts = 128;

// 残す範囲: ゲーム本体とモジュールのデータ・自分のデータ・スタックとヒープ・リニアヒープ。
// 間にある入出力の番地（0x1EC00000〜）は、読むだけで機械の状態が変わる物があるので、絶対に入れない。
struct Range { std::uint32_t begin, end; };
inline constexpr Range Ranges[] = {{0x00100000, 0x04000000}, {0x06000000, 0x10000000}, {0x14000000, 0x1C000000}, {0x30000000, 0x40000000}};

// 読めて書ける領域を集める。書いた数を返す。total はファイル全体の大きさ。
inline unsigned Collect(const crash::Memory &memory, Part (&parts)[MaxParts], std::uint32_t &total) {
    unsigned count = 0;
    std::uint64_t bytes = 0;
    for (const auto &range : Ranges) {
        std::uint32_t at = range.begin;
        crash::Region region;
        for (unsigned guard = 0; guard < 4096 && at < range.end && count < MaxParts && memory.region(at, region) && region.size; ++guard) {
            const std::uint64_t end = std::uint64_t(region.base) + region.size;
            if (end <= at) break;
            const auto stop = std::uint32_t(end < range.end ? end : range.end);
            if ((region.permissions & 3) == 3) {
                parts[count++] = {at, stop - at, 0, region.permissions};
                bytes += stop - at;
            }
            at = stop;
        }
    }
    const std::uint64_t first = sizeof(Header) + std::uint64_t(count) * sizeof(Part);
    if (!count || first + bytes > 0xFFFFFFFFu) { total = 0; return 0; }
    auto offset = std::uint32_t(first);
    for (unsigned i = 0; i < count; ++i) { parts[i].offset = offset; offset += parts[i].size; }
    total = offset;
    return count;
}
} // namespace gohan::game::memory_image
