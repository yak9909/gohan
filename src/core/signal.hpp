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
    bool RaiseOnce() { return !value_.exchange(true, std::memory_order_acq_rel); }

  private:
    std::atomic<bool> value_{false};
};

// スレッド間の小さな状態値。公開と受け取りは同じ規則に揃え、待たない。
template<class T> class AtomicValue {
    static_assert(std::atomic<T>::is_always_lock_free);
  public:
    explicit constexpr AtomicValue(T initial = {}) : value_(initial) {}
    T Get() const { return value_.load(std::memory_order_acquire); }
    void Set(T value) { value_.store(value, std::memory_order_release); }
    bool CompareExchange(T &expected, T value) {
        return value_.compare_exchange_strong(expected, value, std::memory_order_acq_rel, std::memory_order_acquire);
    }
  private:
    std::atomic<T> value_;
};
// ゲーム側の完了印を見た後、対応する結果の読み込み順を保つ。
inline void AcquireFence() { std::atomic_thread_fence(std::memory_order_acquire); }

// 実行中の短い処理を数える。停止時に待機せず、観測された数を確認できる。
class ActivityCount {
  public:
    void Enter() { count_.fetch_add(1, std::memory_order_acq_rel); }
    void Leave() { count_.fetch_sub(1, std::memory_order_acq_rel); }
    unsigned Get() const { return count_.load(std::memory_order_acquire); }
  private:
    std::atomic<unsigned> count_{0};
};

// 自分の Signal を置けない相手（ゲームのスレッド）が 1 バイトで立てる印を読む。立っていれば、その後に読む結果は印より古くならない。
inline bool Raised(const std::uint8_t &mark) { return __atomic_load_n(&mark, __ATOMIC_ACQUIRE) != 0; }
} // namespace gohan::core
