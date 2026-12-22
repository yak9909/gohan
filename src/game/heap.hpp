#pragma once
#include <cstdint>
namespace gohan::game::heap {
enum class Kind { Layout, Resource, Command };
struct Room {
    std::uint32_t free_bytes = 0, contiguous_bytes = 0;
    bool measured = false;
    bool Allows(std::uint32_t total, std::uint32_t contiguous) const {
        return measured && free_bytes >= total && contiguous_bytes >= contiguous;
    }
};
Room Measure(Kind kind, int alignment = 4);
// 自前の Layout を組む前に要る、部品用のヒープの空き（合計 64 KiB・連続 8 KiB）があるか。
bool LayoutRoom();
// 大きな画面を 1 枚ずつ組む間、毎回確かめる: ほかの UI の分（192 KiB）が残っているか。
bool LayoutReserveLeft();

// ヒープの末尾の側から借りた塊。すぐ返す大きな物を、ゲームが頭の側から取る小さな物と混ぜないため。
class TailBlock {
  public:
    TailBlock() = default;
    TailBlock(const TailBlock &) = delete;
    TailBlock &operator=(const TailBlock &) = delete;
    ~TailBlock() { Reset(); }
    // 知らない種類のヒープや、空きが足りない時は false。
    bool Allocate(Kind kind, std::uint32_t bytes, std::uint32_t alignment);
    void Reset(); // 借りたヒープへ返す
    void *Get() const { return memory_; }
  private:
    void *owner_ = nullptr, *memory_ = nullptr;
};
} // namespace gohan::game::heap
