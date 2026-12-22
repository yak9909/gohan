#pragma once
#include "game/romfs.hpp"
#include <cstdint>
#include <memory>

// ゲームの中の .bcres の一覧。作業のスレッドで作る。
namespace gohan::features::world_dev {
class ModelList {
  public:
    unsigned Count() const { return count_; }
    unsigned Base() const { return base_; } // 先頭から、基本のゲームにある分
    const char *Path(unsigned i) const { return text_.get() + entries_[i].text; }
    // 更新と基本の両方にある時は、大きい方（実際に読まれる方が入り切るように）。
    std::uint32_t Bytes(unsigned i) const;
    bool Build(game::romfs::Failure &failure);

  private:
    struct Entry { std::uint32_t text, bytes; };
    std::unique_ptr<char[]> text_;
    std::unique_ptr<Entry[]> entries_;
    unsigned count_ = 0, base_ = 0;
};
} // namespace gohan::features::world_dev
