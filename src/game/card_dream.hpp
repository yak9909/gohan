#pragma once
#include <cstdint>

namespace gohan::game::card::dream {
inline constexpr std::uint64_t Maximum = 999999999999ULL;
enum class PollResult { Pending, Finished, Failed };
// 終了時の読み取り値。カードが開く前の要求、本人の単独画面、終了通知は区別する。
struct ShutdownImage {
    bool sameContext = false, empty = false, ownScreen = false;
    unsigned state = 0, menu = 0, arg = 0;
    int title = 0;
};
constexpr bool CancelQueued(bool childAttached, const ShutdownImage &s) {
    return !childAttached && s.sameContext && s.empty && s.state == 2 && s.menu == 54 && !s.arg && s.title == -1;
}
constexpr bool OwnResult(const ShutdownImage &s) {
    return s.sameContext && s.state == 1 && s.menu == 54 && !s.arg && s.title == -1 && (s.empty || s.ownScreen);
}
constexpr bool RestorePublished(bool finished, const ShutdownImage &s, std::uint64_t shared, unsigned result,
                                std::uint64_t expected, unsigned expectedResult) {
    return finished && OwnResult(s) && shared == expected && result == expectedResult;
}
constexpr bool CancelOwnOut(bool finished, const ShutdownImage &s, bool outPhase, unsigned result) {
    return !finished && OwnResult(s) && s.ownScreen && outPhase && result <= 1;
}
constexpr bool RestoreOutNumber(unsigned result, std::uint64_t shared, std::uint64_t chosen,
                                unsigned published, unsigned beforeResult) {
    return result == 1 && chosen <= Maximum && shared == chosen && published == beforeResult;
}
struct SavedAddress {
    std::uint64_t raw = 0;
    std::uint8_t flags = 0, legacy = 0;
    bool operator==(const SavedAddress &) const = default;
};
struct InitialNumber { std::uint64_t value = 0; unsigned digits = 0; };
constexpr InitialNumber Initial(std::uint64_t number, bool valid) {
    return valid && number <= Maximum ? InitialNumber{number, 12} : InitialNumber{};
}
class InputSession {
  public:
    bool Begin(std::uintptr_t owner, SavedAddress saved, InitialNumber initial) {
        if (Busy() || !owner) return false;
        owner_ = owner; saved_ = saved; initial_ = initial;
        return true;
    }
    bool Attach(std::uintptr_t child) {
        if (!Busy() || !child || child_) return false;
        child_ = child;
        return true;
    }
    bool End(std::uintptr_t child, unsigned result, std::uint64_t value) {
        if (!Busy() || !child || child != child_ || finished_) return false;
        finished_ = true; valid_ = result <= 1 && (result == 0 || value <= Maximum);
        if (valid_ && result == 1 && !aborted_) { commit_ = true; number_ = value; }
        return true;
    }
    void Abort() { if (Busy()) { aborted_ = true; commit_ = false; } }
    bool Busy() const { return owner_ != 0; }
    bool Aborted() const { return aborted_; }
    bool Finished() const { return finished_; }
    bool Valid() const { return finished_ && valid_; }
    bool Commit(std::uintptr_t owner, const SavedAddress &saved, bool stopping = false) const {
        return !stopping && Valid() && commit_ && !aborted_ && owner == owner_ && saved == saved_;
    }
    std::uintptr_t Owner() const { return owner_; }
    std::uintptr_t Child() const { return child_; }
    std::uint64_t Number() const { return number_; }
    InitialNumber Seed() const { return initial_; }
    void Clear() { *this = {}; }
  private:
    std::uintptr_t owner_ = 0, child_ = 0;
    SavedAddress saved_;
    InitialNumber initial_;
    std::uint64_t number_ = 0;
    bool aborted_ = false, finished_ = false, valid_ = false, commit_ = false;
};
// Wire は起動時。画面の要求・更新・取消はゲームのスレッドから呼ぶ。
bool Wire();
// 停止要求は別スレッドからも可。保存の受付を止めるだけで、ゲームの画面は変更しない。
void RequestShutdown();
// 呼び手がゲームの実行とこの機能のコールバックを止めた後に呼ぶ。待機せず全フックを外す。
void Shutdown();
bool CanBegin(std::uintptr_t localPlayer);
bool Begin(std::uintptr_t localPlayer);
PollResult Step();
void Abort();
bool Busy();
} // namespace gohan::game::card::dream
