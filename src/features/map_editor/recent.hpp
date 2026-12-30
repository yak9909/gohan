#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

// 最近使ったアイテム。新しい順に 8 つ。SD に残す形も持つ。PC で試験する。
namespace gohan::features::map_editor {
class Recents {
  public:
    static constexpr std::size_t Size = 8;
    struct Entry {
        std::uint32_t id = 0;
        std::int32_t flags = 0; // メニューの「フラグ」の値（指定なしも含む）
        bool operator==(const Entry &) const = default;
    };
    std::span<const Entry> List() const { return {entries_.data(), count_}; }
    // 使った物を先頭へ。並びが変わったら true。
    bool Use(Entry entry) {
        std::size_t at = 0;
        while (at < count_ && !(entries_[at] == entry)) ++at;
        if (at < count_ && !at) return false;
        if (at == count_ && count_ < Size) ++count_;
        for (std::size_t i = at < count_ ? at : count_ - 1; i > 0; --i) entries_[i] = entries_[i - 1];
        entries_[0] = entry;
        return true;
    }
    std::vector<std::uint8_t> Save() const {
        std::vector<std::uint8_t> out(sizeof(Head) + count_ * sizeof(Entry));
        const Head head{{'G', 'M', 'R', '1'}, std::uint32_t(count_)};
        std::memcpy(out.data(), &head, sizeof(head));
        std::memcpy(out.data() + sizeof(head), entries_.data(), count_ * sizeof(Entry));
        return out;
    }
    // おかしな中身なら何もしない。
    bool Load(std::span<const std::uint8_t> data) {
        Head head;
        if (data.size() < sizeof(head)) return false;
        std::memcpy(&head, data.data(), sizeof(head));
        if (std::memcmp(head.magic, "GMR1", 4) || head.count > Size || data.size() != sizeof(head) + head.count * sizeof(Entry)) return false;
        std::array<Entry, Size> read{};
        std::memcpy(read.data(), data.data() + sizeof(head), head.count * sizeof(Entry));
        for (std::size_t i = 0; i < head.count; ++i) if (read[i].id > 0x7FFF || read[i].flags < 0 || read[i].flags > 0x10000) return false;
        entries_ = read;
        count_ = head.count;
        return true;
    }
  private:
    struct Head { char magic[4]; std::uint32_t count; };
    std::array<Entry, Size> entries_{};
    std::size_t count_ = 0;
};
} // namespace gohan::features::map_editor
