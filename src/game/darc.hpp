#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

// ゲームの画面の資源（DARC）の、中のファイルを探す・小さな資源を作る。PC で試験する。
namespace gohan::game::darc {
struct Entry { std::uint32_t offset = 0, bytes = 0; };
namespace detail {
inline std::uint32_t Word(const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
inline void Put(std::vector<std::uint8_t> &out, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) out.push_back(std::uint8_t(v >> 8 * i)); }
inline void Pad(std::vector<std::uint8_t> &out, std::size_t to) { while (out.size() % to) out.push_back(0); }
} // namespace detail
// 見出し（先頭 28 B）から、表の場所と大きさ。壊れていれば bytes = 0。
inline Entry Table(const std::uint8_t (&head)[28], std::uint64_t size) {
    const auto at = detail::Word(head + 16), bytes = detail::Word(head + 20);
    const bool ok = !std::memcmp(head, "darc", 4) && at >= 28 && bytes >= 12 && bytes <= 0x40000 && std::uint64_t(at) + bytes <= size;
    return ok ? Entry{at, bytes} : Entry{};
}
// 表の中から、名前（フォルダは見ない）で探す。
inline bool Find(const std::vector<std::uint8_t> &table, std::string_view name, std::uint64_t size, Entry &out) {
    if (table.size() < 12) return false;
    const auto count = detail::Word(table.data() + 8);
    if (!count || count > table.size() / 12) return false;
    const std::size_t names = 12 * std::size_t(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto *e = table.data() + 12 * i;
        const auto kind = detail::Word(e);
        const std::size_t at = names + (kind & 0xFFFFFF);
        if (kind >> 24 || at + 2 * (name.size() + 1) > table.size()) continue;
        bool same = true;
        for (std::size_t k = 0; same && k <= name.size(); ++k)
            same = table[at + 2 * k] == (k < name.size() ? std::uint8_t(name[k]) : 0) && !table[at + 2 * k + 1];
        if (!same) continue;
        out = {detail::Word(e + 4), detail::Word(e + 8)};
        return out.bytes && std::uint64_t(out.offset) + out.bytes <= size;
    }
    return false;
}
// 資源の全体が手元にある時に、名前で探す。
inline bool Find(const std::vector<std::uint8_t> &archive, const char *name, Entry &out) {
    std::uint8_t head[28];
    if (archive.size() < sizeof(head)) return false;
    std::memcpy(head, archive.data(), sizeof(head));
    const auto at = Table(head, archive.size());
    return at.bytes && Find({archive.begin() + at.offset, archive.begin() + at.offset + at.bytes}, name, archive.size(), out);
}
// 絵だけの資源（timg/<名前>）。名前は ASCII。
class Writer {
  public:
    void Add(std::string name, std::vector<std::uint8_t> data) { files_.push_back({std::move(name), std::move(data)}); }
    std::size_t Count() const { return files_.size(); }
    std::vector<std::uint8_t> Build() const {
        const std::uint32_t entries = std::uint32_t(files_.size()) + 3; // 根・「.」・timg
        std::vector<std::uint8_t> names;
        const auto name = [&](std::string_view text) {
            const auto at = std::uint32_t(names.size());
            for (const char c : text) { names.push_back(std::uint8_t(c)); names.push_back(0); }
            names.insert(names.end(), 2, 0);
            return at;
        };
        std::vector<std::uint32_t> at{name(""), name("."), name("timg")};
        for (const auto &f : files_) at.push_back(name(f.name));
        const std::uint32_t table = 12 * entries + std::uint32_t(names.size());
        std::uint32_t place = Align(28 + table);
        const std::uint32_t payload = place;
        std::vector<std::uint8_t> out;
        for (unsigned i = 0; i < 4; ++i) out.push_back(std::uint8_t("darc"[i]));
        out.insert(out.end(), {0xFF, 0xFE, 28, 0});
        detail::Put(out, 0x01000000);
        std::uint32_t total = place;
        for (const auto &f : files_) total = Align(total) + std::uint32_t(f.data.size());
        out.reserve(total); // 足しながら伸ばすと、使わない分まで持ち続ける
        for (const auto v : {total, std::uint32_t(28), table, payload}) detail::Put(out, v);
        for (std::uint32_t i = 0; i < 3; ++i) for (const auto v : {at[i] | 0x01000000u, i ? i - 1 : 0u, entries}) detail::Put(out, v);
        for (std::size_t i = 0; i < files_.size(); ++i) {
            place = Align(place);
            for (const auto v : {at[i + 3], place, std::uint32_t(files_[i].data.size())}) detail::Put(out, v);
            place += std::uint32_t(files_[i].data.size());
        }
        out.insert(out.end(), names.begin(), names.end());
        for (const auto &f : files_) {
            detail::Pad(out, 128);
            out.insert(out.end(), f.data.begin(), f.data.end());
        }
        return out;
    }
  private:
    static std::uint32_t Align(std::uint32_t v) { return (v + 127) & ~127u; }
    struct File { std::string name; std::vector<std::uint8_t> data; };
    std::vector<File> files_;
};
} // namespace gohan::game::darc
