#pragma once
#include "core/signal.hpp"

namespace gohan::game::card {
// 最終停止で実行中のソパカ処理を観測する。ゲームのフレームや入力が停止しても待ち続けない。
inline core::ActivityCount activeCallbacks;
class CallbackScope {
public:
    CallbackScope() { activeCallbacks.Enter(); }
    ~CallbackScope() { activeCallbacks.Leave(); }
    CallbackScope(const CallbackScope &) = delete;
    CallbackScope &operator=(const CallbackScope &) = delete;
};
inline unsigned ActiveCallbacks() { return activeCallbacks.Get(); }
} // namespace gohan::game::card
