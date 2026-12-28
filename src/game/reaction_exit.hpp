#pragma once
#include <cstdint>

namespace gohan::game::reaction_exit {
enum class State { Clear, Waiting, Unsupported };
// ゲームフレームで呼ぶ。本人の純正リアクション帳のみ、純正取消と同じ退場を要求する。
// Clear は帳の最終破棄まで確認した意味。地図・タブの復帰は呼出元が別途確認する。

namespace detail {
struct Identity {
    std::uintptr_t scene = 0, save = 0;
    unsigned slot = 4;
    std::uint16_t player = 0, town = 0;
    bool operator==(const Identity &) const = default;
    explicit operator bool() const { return scene && save && slot < 4 && player && town; }
};
struct Observation {
    std::uintptr_t managerBook = 0, liveBook = 0;
    bool readable = false, stock = false, normal = false, ready = false, waiting = false, closing = false;
};
enum class Action { Clear, Wait, Reject, CloseBook };
constexpr Action Decide(const Observation &s) {
    if (!s.readable) return Action::Reject;
    if (!s.managerBook && !s.liveBook) return Action::Clear;
    // 入場途中、または退場アニメの後で破棄要求が済んだ状態。
    if (!s.managerBook || !s.liveBook) return Action::Wait;
    if (s.managerBook != s.liveBook || !s.stock || !s.normal) return Action::Reject;
    if (!s.ready || !s.waiting || s.closing) return Action::Wait;
    return Action::CloseBook;
}
} // namespace detail

// 機能ごとに1つ持ち、操作の開始・中止・終了で初期化する。他の帳へ要求を引き継がない。
class Session {
  public:
    bool Track(detail::Identity who, const detail::Observation &s) {
        if (!who || !s.readable) return false;
        const auto book = s.managerBook ? s.managerBook : s.liveBook;
        if (s.managerBook && s.liveBook && s.managerBook != s.liveBook) return false;
        if (!started_) {
            owner_ = who; book_ = book; started_ = true;
        }
        if (owner_ != who || (book && (closed_ || book_ != book))) return false;
        if (!book) closed_ = true;
        return true;
    }
    bool Same(detail::Identity who) const { return started_ && who && who == owner_; }
  private:
    detail::Identity owner_{};
    std::uintptr_t book_ = 0;
    bool started_ = false, closed_ = false;
};
State Close(Session &);
bool SameOwner(const Session &);
} // namespace gohan::game::reaction_exit