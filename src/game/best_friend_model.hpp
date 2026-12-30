#pragma once
#include <array>
#include <cstdint>

namespace gohan::game::best_friend::detail {
constexpr unsigned VillageSlot(unsigned raw, unsigned mode, unsigned original) {
    if (raw < 4) return raw;
    return raw < 8 && mode == 2 && original < 4 ? original : 4;
}
struct Owner {
    std::uintptr_t manager = 0, save = 0;
    std::uint32_t resident = 0;
    unsigned slot = 4;
    bool Valid() const { return manager && save && resident && slot < 4; }
    bool operator==(const Owner &) const = default;
};

enum class Service { Unknown, Busy, Disconnected, Connected };
using Services = std::array<std::uint8_t, 10>;
constexpr Service Inspect(const Services &q) {
    for (unsigned i = 0; i < 9; ++i)
        if (q[i]) return Service::Busy;
    return q[9] == 0 ? Service::Disconnected : q[9] == 8 ? Service::Connected : Service::Busy;
}

enum class Reason { None, Startup, NetworkError };
enum class StopAction { Ignore, Cancel, Recover };
constexpr StopAction ClassifyStop(unsigned service, bool own, bool error, bool enabled) {
    if (service!=3 || !own) return StopAction::Ignore;
    return error && enabled ? StopAction::Recover : StopAction::Cancel;
}
struct Observation {
    Owner owner{};
    Service service = Service::Unknown;
    bool safe = false, error = false, island = false;
};

// 起動補完または、純正が通信エラーで接続を止めた時にだけ候補を持つ。
class Recovery {
  public:
    static constexpr unsigned StartupDelay = 30, ErrorDelay = 150, Expiry = 9000;
    void Cancel() { *this = {}; }
    void CancelError() { if (reason_ == Reason::NetworkError) Cancel(); }
    void Arm(Reason reason, Owner owner) {
        if (!owner.Valid() || reason == Reason::None) return;
        if (owner_ == owner && reason_ == reason) return; // 純正の繰り返す停止要求で期限を延ばさない。
        owner_ = owner; reason_ = reason; age_ = stable_ = attempts_ = 0;
    }
    void Retry(Owner owner) {
        if (reason_!=Reason::None || !owner.Valid() || attempts_>=3) return;
        owner_=owner; reason_=Reason::NetworkError; stable_=age_=0; ++attempts_;
    }
    Reason Pending() const { return reason_; }
    Reason Step(const Observation &s, bool enabled) {
        if (!enabled) CancelError();
        if (reason_ == Reason::None) return Reason::None;
        if (s.island) { stable_=0; return Reason::None; }
        if (++age_ > Expiry || (s.owner.Valid() && (s.owner.resident!=owner_.resident || s.owner.slot!=owner_.slot))) {
            Cancel(); return Reason::None;
        }
        if (!s.owner.Valid() || s.error) {
            stable_ = 0; return Reason::None;
        }
        // 純正が自分で再接続した場合は、こちらから次の要求を出さない。
        if (s.service == Service::Connected) {
            Cancel(); return Reason::None;
        }
        if (!s.safe || s.service != Service::Disconnected) {
            stable_ = 0; return Reason::None;
        }
        const unsigned delay = reason_ == Reason::Startup ? StartupDelay : ErrorDelay * (1u+attempts_);
        if (++stable_ < delay) return Reason::None;
        const auto reason = reason_;
        reason_=Reason::None;
        return reason;
    }
  private:
    unsigned attempts_=0;
    Owner owner_{};
    Reason reason_ = Reason::None;
    unsigned age_ = 0, stable_ = 0;
};
} // namespace gohan::game::best_friend::detail
