#pragma once
#include <cstdint>
#include <vector>

// マップエディターでマスを直に書き替えた事を、相手へ順に伝える列。ゲームに触れない。PC で試験する。
namespace gohan::game::field_share {
struct Change {
    std::uint32_t value = 0; // 消した物、または置いた物（旗ごと）
    std::uint8_t x = 0, y = 0;
    bool erase = false;
    std::uint8_t wait = 0;   // 伝えるまでのフレーム。相手の画面で、まだ飛んでいる途中の物を消す時に待つ
};
struct Port {
    void (*send)(const Change &);
    bool (*empty)(std::uint8_t x, std::uint8_t y); // 自分の側のマスが空いているか
};
class Outbox {
  public:
    // 1 フレームに送る数。広く消しても、通信の列をあふれさせない。
    static constexpr unsigned PerFrame = 8, Delayed = 32;
    explicit Outbox(const Port &port) : port_(port) {}
    // 伝える順番は、書き替えた順のまま。村全体を一度に変える事もあるので、列は要るだけ伸ばす。
    void Add(const Change &change) {
        if (change.wait) {
            for (auto &one : delayed_) if (!one.wait) { one = change; return; }
        }
        items_.push_back(change);
    }
    void Step() {
        for (unsigned i = 0; i < PerFrame && Waiting(); ++i) port_.send(Pop());
        for (auto &one : delayed_) {
            if (!one.wait || --one.wait) continue;
            // 待っている間に自分が置き直したマスは、伝えない。
            if (port_.empty(one.x, one.y)) port_.send(one);
        }
    }
    void Clear() {
        std::vector<Change>().swap(items_);
        first_ = 0;
        for (auto &one : delayed_) one.wait = 0;
    }
    std::size_t Waiting() const { return items_.size() - first_; }

  private:
    Change Pop() {
        const Change change = items_[first_++];
        if (first_ == items_.size()) { // 送り終えたら、メモリも返す
            std::vector<Change>().swap(items_);
            first_ = 0;
        }
        return change;
    }
    const Port &port_;
    std::vector<Change> items_;
    std::size_t first_ = 0;
    Change delayed_[Delayed]{};
};
} // namespace gohan::game::field_share
