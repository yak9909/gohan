#pragma once
#include <cstdint>

// 持ち物の画面で、枠に印を付けて選ぶ時の判断。ゲームに触らず、PC で試験する。
namespace gohan::game::pocket_select {
constexpr bool Empty(std::uint32_t word) { return (word & 0x7FFF) == 0x7FFE; }
constexpr std::uint32_t SelectedWord(std::uint16_t id, std::uint16_t flags) {
    return Empty(id) ? 0u : std::uint32_t(id & 0x7FFF) | (std::uint32_t(flags) << 16);
}
enum class Mode : std::uint8_t { Off, One }; // One: 別の枠を押すと印が移る
class Marks {
  public:
    static constexpr unsigned Slots = 16;
    void Begin(Mode mode) { mode_ = mode; mask_ = 0; }
    Mode Now() const { return mode_; }
    std::uint16_t Mask() const { return mask_; }
    bool Has(unsigned slot) const { return slot < Slots && (mask_ >> slot & 1); }
    unsigned Count() const { return unsigned(__builtin_popcount(mask_)); }
    int First() const { return mask_ ? __builtin_ctz(mask_) : -1; }
    // 枠を押した。印の付き方が変われば true。持ち物の枠でない番号（手紙・ゴミ箱など）と、空の枠は見ない。
    bool Press(int slot, bool empty) {
        if (mode_ == Mode::Off || slot < 0 || slot >= int(Slots) || empty) return false;
        const auto bit = std::uint16_t(1u << slot);
        if (bit == mask_) return false;
        mask_ = bit;
        return true;
    }

  private:
    Mode mode_ = Mode::Off;
    std::uint16_t mask_ = 0;
};
} // namespace gohan::game::pocket_select
