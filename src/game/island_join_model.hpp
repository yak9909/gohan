#pragma once
#include "core/signal.hpp"
#include "game/island_join.hpp"
#include "game/island_search.hpp"
#include <span>

namespace gohan::game::island_join::detail {
using island_sessions::CanJoin;
using island_sessions::Session;
// 予約だけ普通の部屋移動を越す。本人の保存実体が未ロードの短時間に限り保留。
// 別の有効な保存実体・住人番号を見たら即座に拒否し、通信開始には常に厳密一致が必要。
constexpr bool TravellingOwner(bool sameNet, bool sameSave, bool missingSave, unsigned slot, unsigned expected,
                              bool transition, unsigned &absent) {
    if (!sameNet || (slot!=expected && slot!=4)) return false;
    if (sameSave && slot==expected) { absent=0; return true; }
    return missingSave && transition && ++absent<=180;
}

inline bool FindExact(std::span<const Session> rows, std::uint32_t id) {
    if (!id || rows.size() > island_sessions::MaxSessions) return false;
    bool found = false;
    for (const auto &row : rows) {
        if (row.id != id) continue;
        if (found || !CanJoin(row)) return false;
        found = true;
    }
    return found;
}

// 予約は一個。出航要求を受け取った後は失敗・取消でも純正ランダム処理へ渡さない。
enum class Phase : unsigned {
    Idle, Validating, Armed, Departing, Checking, Joining, Accepted, Rejecting,
    Done, Unavailable, Error, Cancelled
};
constexpr bool CanReserveNew(island_search::Status state, bool available, bool sameList) {
    return available && sameList && (state==island_search::Status::Ready || state==island_search::Status::Empty);
}
enum class Intent { Selected, New };
enum class Route { Stock, Reject, Target, Create };
constexpr bool Protected(Phase p) {
    return p == Phase::Armed || p == Phase::Departing || p == Phase::Checking ||
           p == Phase::Joining || p == Phase::Accepted || p == Phase::Rejecting;
}
constexpr Status Public(Phase p) {
    switch (p) {
    case Phase::Idle: return Status::Idle;
    case Phase::Validating: return Status::Validating;
    case Phase::Armed: case Phase::Departing: case Phase::Checking: case Phase::Joining: return Status::Armed;
    case Phase::Accepted: case Phase::Done: return Status::Started;
    case Phase::Unavailable: return Status::Unavailable;
    case Phase::Rejecting: case Phase::Error: return Status::Failed;
    case Phase::Cancelled: return Status::Cancelled;
    }
    return Status::Failed;
}
class Gate {
public:
    Phase State() const { return state_.Get(); }
    bool Busy() const { const auto p = State(); return Protected(p) || p == Phase::Validating; }
    bool Stopped() const { return stopped_.Get(); }
    bool Begin() {
        auto p = State();
        return !Stopped() && !Busy() && state_.CompareExchange(p, Phase::Validating);
    }
    bool Arm() {
        auto p = Phase::Validating;
        return !Stopped() && state_.CompareExchange(p, Phase::Armed);
    }
    void ValidationFailed(bool unavailable) {
        auto p = Phase::Validating;
        state_.CompareExchange(p, unavailable ? Phase::Unavailable : Phase::Error);
    }
    void Departing() {
        auto p = Phase::Armed;
        state_.CompareExchange(p, Phase::Departing);
    }
    Route Claim(bool matches, Intent intent = Intent::Selected) {
        auto p = State();
        if (!Protected(p)) return Route::Stock;
        if (p != Phase::Armed && p != Phase::Departing) return Route::Reject;
        if (!matches || Stopped()) {
            state_.CompareExchange(p, Phase::Rejecting);
            return Route::Reject;
        }
        if (!state_.CompareExchange(p, Phase::Checking)) return Route::Reject;
        return intent == Intent::New ? Route::Create : Route::Target;
    }
    bool Commit() {
        auto p = Phase::Checking;
        return !Stopped() && state_.CompareExchange(p, Phase::Joining);
    }
    void CheckedFailure() {
        auto p = Phase::Checking;
        state_.CompareExchange(p, Phase::Rejecting);
    }
    void Joined(bool ok) {
        auto p = Phase::Joining;
        state_.CompareExchange(p, ok ? Phase::Accepted : Phase::Rejecting);
    }
    void Cancel(bool departing) {
        for (unsigned i = 0; i < 8; ++i) {
            auto p = State();
            Phase next;
            if (p == Phase::Validating) next = Phase::Cancelled;
            else if (p == Phase::Armed) next = departing ? Phase::Rejecting : Phase::Cancelled;
            else if (p == Phase::Departing || p == Phase::Checking) next = Phase::Rejecting;
            else return; // 確定後の通信取消は純正画面へ任せる。
            if (state_.CompareExchange(p, next)) return;
        }
    }
    // 原生出航終了を確認してからだけ保護を解く。拒否は同じ出航の再試行にも維持。
    void FailedDeparture() {
        auto p = State();
        if (Protected(p) && p != Phase::Joining) state_.CompareExchange(p, Phase::Error);
    }
    void Retire() {
        auto p = State();
        if (p == Phase::Accepted) state_.CompareExchange(p, Phase::Done);
        else if (p == Phase::Rejecting || p == Phase::Departing) state_.CompareExchange(p, Phase::Error);
    }
    void Stop() { stopped_.Set(); Cancel(true); }
private:
    core::AtomicValue<Phase> state_{Phase::Idle};
    core::Signal stopped_;
};
}