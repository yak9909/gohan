#pragma once
// 漢字変換の試験用に、辞書の資源と圧縮されたコードを合成する。本物の中身は使わない。
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace kanji_fixture {
using Bytes = std::vector<std::uint8_t>;
inline void Put(Bytes &b, std::size_t at, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) b.at(at + i) = std::uint8_t(v >> (i * 8)); }
inline void PutBig(Bytes &b, std::size_t at, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) b.at(at + i) = std::uint8_t(v >> (24 - i * 8)); }

// 末尾から解く形式へ詰める。先頭の raw バイトは圧縮しない。
inline Bytes Pack(const Bytes &data, std::size_t raw, std::size_t window = 4098) {
    Bytes reversed;
    std::size_t out = data.size();
    while (out > raw) {
        const auto flagsAt = reversed.size();
        reversed.push_back(0);
        for (unsigned mask = 0x80; mask && out > raw; mask >>= 1) {
            std::size_t best = 0, from = 0;
            for (std::size_t gap = 3; gap <= window && gap <= data.size() - out; ++gap) {
                std::size_t n = 0;
                while (n < 18 && n < out - raw && data[out - 1 - n] == data[out - 1 - n + gap]) ++n;
                if (n > best) { best = n; from = gap; }
            }
            if (best >= 3) {
                const unsigned token = unsigned(best - 3) << 12 | unsigned(from - 3);
                reversed[flagsAt] |= mask;
                reversed.push_back(std::uint8_t(token >> 8));
                reversed.push_back(std::uint8_t(token));
                out -= best;
            } else reversed.push_back(data[--out]);
        }
    }
    Bytes packed(data.begin(), data.begin() + std::ptrdiff_t(raw));
    packed.insert(packed.end(), reversed.rbegin(), reversed.rend());
    packed.resize(packed.size() + 8);
    const auto size = packed.size();
    Put(packed, size - 8, 8u << 24 | std::uint32_t(size - raw));
    Put(packed, size - 4, std::uint32_t(data.size() - size));
    return packed;
}

struct Dictionary { Bytes bytes; std::uint32_t offsets[6]{}, sizes[6]{}; };
// 並びは njcon・njexyomi・njfzk・njtan・njubase1・njubase2。データの並び順は変えて置く。
inline Dictionary MakeDictionary(std::size_t total, const std::uint32_t *sizes = nullptr) {
    constexpr std::uint32_t None = 0xFFFFFFFF;
    const char *names[] = {"njcon.a", "njexyomi.a", "njfzk.a", "njtan.a", "njubase1.a", "njubase2.a"};
    constexpr unsigned placed[] = {3, 0, 5, 1, 4, 2};
    Dictionary d;
    auto &b = d.bytes;
    b.resize(total);
    Put(b, 0, 40);
    const auto dirHash = 40u, dirs = 44u;
    auto name = [&](std::size_t at, const char *text) { for (std::size_t i = 0; text[i]; ++i) b[at + i * 2] = std::uint8_t(text[i]); };
    const std::uint32_t ja = 24, sub = ja + 24 + 16, dirBytes = sub + 24 + 4;
    auto dir = [&](std::uint32_t at, std::uint32_t parent, std::uint32_t child, std::uint32_t file, std::uint32_t next, const char *text) {
        Put(b, dirs + at, parent); Put(b, dirs + at + 4, None); Put(b, dirs + at + 8, child); Put(b, dirs + at + 12, file);
        Put(b, dirs + at + 16, next); Put(b, dirs + at + 20, std::uint32_t(std::strlen(text) * 2)); name(dirs + at + 24, text);
    };
    const auto fileHash = dirs + dirBytes, files = fileHash + 4;
    std::uint32_t entries[7]{};
    for (unsigned i = 0; i < 6; ++i) entries[i + 1] = entries[i] + 32 + ((std::uint32_t(std::strlen(names[i])) * 2 + 3) & ~3u);
    dir(0, 0, ja, None, None, ""); dir(ja, 0, sub, entries[0], sub, "JA_small"); dir(sub, ja, None, entries[1], 0, "32");
    Put(b, dirHash, ja);
    Put(b, fileHash, 0);
    const auto data = (files + entries[6] + 15) & ~15u;
    const std::uint32_t header[] = {40, dirHash, 4, dirs, dirBytes, fileHash, 4, files, entries[6], data};
    for (unsigned i = 0; i < 10; ++i) Put(b, i * 4, header[i]);
    std::uint32_t at = 16;
    for (const auto i : placed) {
        const auto size = sizes ? sizes[i] : 0x401 + i * 0x123;
        d.offsets[i] = data + at; d.sizes[i] = size;
        for (std::uint32_t k = 0; k < size; ++k) b[data + at + k] = std::uint8_t(k * 7 + i * 31);
        std::memcpy(&b[data + at], "NJDC", 4); std::memcpy(&b[data + at + size - 4], "NJDC", 4);
        PutBig(b, data + at + 8, i == 1 || i == 4 || i == 5 ? 0x50000 : 0x10000); // 見出しの要る辞書
        const std::uint32_t slots[] = {0x30, 0x34, 0x44, 0x64, 0x3C, 0x2C, 0x28};
        for (unsigned k = 0; k < 7; ++k) PutBig(b, data + at + slots[k], 0x80 + k * 16 + i);
        PutBig(b, data + at + 0x38, i == 4);
        at += (size + 15) & ~15u;
    }
    for (unsigned i = 0; i < 6; ++i) {
        const auto e = files + entries[i];
        const auto last = i == 0 || i == 5;
        Put(b, e, i ? sub : ja); Put(b, e + 4, last ? None : entries[i + 1]);
        Put(b, e + 8, d.offsets[i] - data); Put(b, e + 16, d.sizes[i]);
        Put(b, e + 24, i == 5 ? None : entries[i + 1]);
        Put(b, e + 28, std::uint32_t(std::strlen(names[i]) * 2)); name(e + 32, names[i]);
    }
    return d;
}
} // namespace kanji_fixture
