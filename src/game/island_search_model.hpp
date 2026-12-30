#pragma once
#include "game/island_search.hpp"
#include "core/signal.hpp"
#include <array>

namespace gohan::game::island_search {
namespace detail {
using island_sessions::Session;
using island_sessions::Reception;
using island_sessions::MaxSessions;
// 取得対象は純正の島の種類、または既存のPretendo対応で使う種類のみ。
constexpr bool IslandMode(unsigned mode) { return mode == 3002 || mode == 33; }
constexpr bool ListLimit(unsigned capacity) { return capacity == 1 || capacity == MaxSessions; }
// 既存の一覧を保持した更新だけ。検索中は古い結果の確定を許さない。
constexpr bool ListState(Status state) {
    return state == Status::Searching || state == Status::Ready || state == Status::Empty;
}
constexpr bool CanRefresh(Status state, bool connected, bool pending, bool closing) {
    return (state == Status::Ready || state == Status::Empty) && connected && !pending && !closing;
}
// 純正接続要求キュー8枠、処理中1枠、接続済みビット。3はインターネットのフレンド通信サービス。
struct Services {
    std::array<std::uint8_t, 10> value{};
    bool OnlyFriend() const {
        if (value[9] & ~8u) return false;
        for (unsigned i=0;i<9;++i) if (value[i] && (value[i]&0x7Fu)!=8u) return false;
        return true;
    }
    bool Quiet() const {
        for (unsigned i=0;i<9;++i) if (value[i]) return false;
        return OnlyFriend();
    }
    bool Requested() const {
        for (unsigned i=0;i<9;++i)
            if ((value[i]&0x7Fu)==8u) return !(value[i]&0x80u);
        return (value[9]&8u)!=0;
    }
    bool StartingFriend() const {
        return OnlyFriend() && value[8]==8 && !value[9] && Requested();
    }
    bool Connected() const { return Quiet() && value[9]==8u; }
    bool Disconnected() const { return Quiet() && !value[9]; }
};
constexpr bool NativeDrained(Status state, bool pending, bool closing) {
    return state!=Status::Connecting && state!=Status::Searching && !pending && !closing;
}
struct Found {
    std::uint32_t mode, id, count, least, most;
    std::uint8_t opened;
};
struct Snapshot {
    std::array<Session, MaxSessions> rows{};
    unsigned count = 0, capacity = 0;
    bool Add(Found value, unsigned mode) {
        if (!IslandMode(mode) || value.mode != mode || !value.id || !value.count || !value.least || value.least > value.most ||
            !value.most || value.most > 4 || value.count > value.most)
            return false;
        if (!ListLimit(capacity) || count >= capacity) return false;
        for (unsigned i = 0; i < count; ++i) if (rows[i].id == value.id) return false;
        // ゲームの応答が持つ実人数と定員。純正の島の人数範囲だけを通す。
        const auto reception = value.opened == 1 ? Reception::Open :
            value.opened == 0 ? Reception::Closed : Reception::Unknown;
        rows[count++] = {value.id, std::uint8_t(value.count), std::uint8_t(value.most), reception};
        return true;
    }
};
// ネット側からの公開は1回。Start が再び許可されるまで読み取り値の上書きはない。
enum class Phase : unsigned { Idle, Requested, Running, Ready, Failed };
class Exchange {
public:
    bool Request() {
        const auto phase = phase_.Get();
        if (phase == Phase::Requested || phase == Phase::Running || stopped_.Get()) return false;
        cancel_.Set(false);
        phase_.Set(Phase::Requested);
        return true;
    }
    bool Claim() {
        auto p = Phase::Requested;
        return phase_.CompareExchange(p, Phase::Running);
    }
    void Cancel() {
        cancel_.Set();
        auto requested = Phase::Requested;
        phase_.CompareExchange(requested, Phase::Failed);
    }
    void Stop() { stopped_.Set(); Cancel(); }
    bool Cancelled() const { return cancel_.Get() || Stopped(); }
    bool Stopped() const { return stopped_.Get(); }
    Phase State() const { return phase_.Get(); }
    bool Pending() const { const auto p = State(); return p == Phase::Requested || p == Phase::Running; }
    void Finish(bool ok, const Snapshot &value = {}) {
        result_ = value;
        phase_.Set(ok && !Cancelled() ? Phase::Ready : Phase::Failed);
    }
    const Snapshot &Value() const { return result_; } // Ready を acquire で読んだ後のみ
private:
    core::AtomicValue<Phase> phase_{Phase::Idle};
    core::Signal cancel_, stopped_;
    Snapshot result_{};
};
}
}
