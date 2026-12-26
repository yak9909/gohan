#pragma once
#include <atomic>
#include <cstdint>

namespace gohan::core {
// 水準と一度だけの知らせ。公開中でも取りこぼさず、読み書きは待たない。
class Signal {
  public:
    void Set(bool value = true) { value_.store(value, std::memory_order_release); }
    bool Get() const { return value_.load(std::memory_order_acquire); }
    bool Take() { return value_.exchange(false, std::memory_order_acq_rel); }

  private:
    std::atomic<bool> value_{false};
};

// 自分の Signal を置けない相手（ゲームのスレッド）が 1 バイトで立てる印を読む。立っていれば、その後に読む結果は印より古くならない。
inline bool Raised(const std::uint8_t &mark) { return __atomic_load_n(&mark, __ATOMIC_ACQUIRE) != 0; }
} // namespace gohan::core
