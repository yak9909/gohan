#pragma once
#include <cstdint>

namespace gohan::game::card::dream {
inline constexpr std::uint64_t Maximum = 999999999999ULL;
enum class PollResult { Pending, Finished, Failed };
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
    bool Commit(std::uintptr_t owner, const SavedAddress &saved) const {
        return Valid() && commit_ && !aborted_ && owner == owner_ && saved == saved_;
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
void Shutdown();
bool CanBegin(std::uintptr_t localPlayer);
bool Begin(std::uintptr_t localPlayer);
PollResult Step();
void Abort();
bool Busy();
} // namespace gohan::game::card::dream
