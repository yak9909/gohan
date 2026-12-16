#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

// 模様替えのゴミ箱の、ゲームのメモリに触れない部分。
namespace gohan::game::room_trash::rules {
inline constexpr int RecordCount = 112;        // 家具の記録とチップの数
inline constexpr std::uint32_t RecordBytes = 32;

// ゴミ箱の当たり（下画面の画素、左上が原点）。元の部品の当たりのペインの範囲で、画面の左と下へはみ出す。
inline constexpr float HitLeft = -5.0f, HitRight = 42.0f, HitTop = 193.5f, HitBottom = 246.5f;
constexpr bool Over(int x, int y) {
    return float(x) >= HitLeft && float(x) < HitRight && float(y) >= HitTop && float(y) < HitBottom;
}
// 記録のポインタ → 番号。表の中を正しく指していなければ -1。
constexpr int RecordIndex(std::uint32_t table, std::uint32_t record) {
    if (record < table || (record - table) % RecordBytes) return -1;
    const auto index = (record - table) / RecordBytes;
    return index < std::uint32_t(RecordCount) ? int(index) : -1;
}

// 掴んでいる家具。範囲選択でまとめて掴むと複数になる。
struct Held {
    std::int16_t record = -1;
    std::uintptr_t chip = 0, actor = 0;
};
class HeldList {
  public:
    void Clear() { count_ = 0; }
    // 範囲外と、もうある番号は足さない。
    bool Add(int record) {
        if (record < 0 || record >= RecordCount || Find(record)) return false;
        items_[count_++] = {std::int16_t(record), 0, 0};
        return true;
    }
    Held *Find(int record) {
        for (auto &held : Items()) if (held.record == record) return &held;
        return nullptr;
    }
    // 消せない物（実体が無い物など）を除く。
    template <class Keep> void Filter(Keep keep) {
        std::size_t out = 0;
        for (auto &held : Items())
            if (keep(held)) items_[out++] = held;
        count_ = out;
    }
    std::span<Held> Items() { return {items_, count_}; }
  private:
    Held items_[RecordCount]{};
    std::size_t count_ = 0;
};
} // namespace gohan::game::room_trash::rules
