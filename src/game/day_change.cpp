#include "game/day_change.hpp"
#include "core/signal.hpp"
#include "game/day_change_switches.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/shizue_skip.hpp"

namespace gohan::game::day_change {
namespace {
using Address = std::uintptr_t;
Switches switches(NativePatchMemory());

// しずえ画面の「準備しています」と同じ手順。会話の部品が頼む所だけを、自分で行う。
constexpr Address ResetTalk = 0x002F9D3C, TalkState = 0x0094D884, ClearMarks = 0x0023CBB8, FillRequest = 0x0027EB34;
constexpr Address Holds = 0x00583554, RaiseHold = 0x0058B934, DropHold = 0x0058BA10; // 準備の間だけ立てる印
constexpr Address ThreadIdle = 0x004DAFA4, StartThread = 0x003046C0, KeepAwake = 0x001E62F8;
constexpr CodeCheck Checks[] = {{ResetTalk, 16, 0xF9C79F73}, {ClearMarks, 16, 0x74D8A01C}, {FillRequest, 16, 0x3AA54D1E}, {Holds, 16, 0x1979A595}, {RaiseHold, 16, 0xC3B86757},
                                {DropHold, 16, 0x10381366}, {ThreadIdle, 16, 0xE2F61503}, {StartThread, 16, 0x39DF2966}, {KeepAwake, 16, 0x19F80EA2}, {generated::Villager_RunDailyUpdateOnce_addr, 16, 0xAA7A52C2}};
constexpr int PrepareHold = 26, Succeeded = 2;
constexpr unsigned SelectRoom = 0x63, ResultAt = 44 / 4, DoneAt = 48; // 頼む物の中の場所
constexpr unsigned StartFrames = 300; // ほかの読み書きが終わるのを待つ上限

enum class Stage { Idle, Wanted, Running, Done, Failed };
Stage stage = Stage::Idle;
unsigned waited = 0;
bool ready = false;
core::Signal with_skip;
alignas(8) std::uint32_t request[32]{}; // ゲームが使うのは 56 バイト

template <class R = void, class... Args> R Call(Address at, Args... args) { return reinterpret_cast<R (*)(Args...)>(at)(args...); }
bool InSelectRoom() { return *reinterpret_cast<const generated::g_CurrentRoomId_t *>(generated::g_CurrentRoomId_addr) == SelectRoom; }
void Hold(bool on) { Call(on ? RaiseHold : DropHold, Call<void *>(Holds), PrepareHold); }
bool Start() {
    auto *const talk = *reinterpret_cast<void *const *>(TalkState);
    if (!talk || !Call<int>(ThreadIdle)) return false; // 会話が先に始めた準備などが動いている間は、何も触らずに待つ
    Call(ResetTalk, talk);
    Call(ClearMarks);
    Call(FillRequest, static_cast<void *>(request));
    return Call<int>(StartThread, static_cast<void *>(request)) != 0;
}
shizue_skip::Gate Gate() {
    if (!with_skip.Get()) return stage == Stage::Running ? shizue_skip::Gate::Wait : shizue_skip::Gate::Open; // 始めた準備は、終わるまで待つ
    switch (stage) {
    case Stage::Idle: stage = Stage::Wanted; waited = 0; return shizue_skip::Gate::Wait;
    case Stage::Done: return shizue_skip::Gate::Open;
    case Stage::Failed: return shizue_skip::Gate::Shut;
    default: return shizue_skip::Gate::Wait;
    }
}
} // namespace

Result Wire() {
    const auto result = switches.Wire();
    ready = VerifyNative(Checks);
    if (ready) shizue_skip::SetGate(Gate);
    return result;
}
void Shutdown() {
    shizue_skip::SetGate(nullptr);
    ready = false;
    switches.Shutdown();
}
Result Keep(unsigned group, std::uint32_t mask) { return switches.Set(group, mask); }
Result SetWithSkip(bool on) {
    if (!ready) return Result::Unsupported;
    with_skip.Set(on);
    return Result::Ok;
}
bool WithSkip() { return with_skip.Get(); }
bool Preparing() { return stage == Stage::Wanted || stage == Stage::Running; }
Event Step() {
    switch (stage) {
    case Stage::Idle: return Event::None;
    case Stage::Wanted:
        if (!InSelectRoom() || !with_skip.Get()) { stage = Stage::Idle; return Event::None; }
        if (!Start()) {
            if (++waited < StartFrames) return Event::None;
            stage = Stage::Failed;
            return Event::Failed;
        }
        Hold(true);
        stage = Stage::Running;
        return Event::Started;
    case Stage::Running: {
        Call(KeepAwake, 1);
        auto *const done = reinterpret_cast<std::uint8_t *>(request) + DoneAt;
        if (!core::Raised(*done)) return Event::None;
        const bool ok = request[ResultAt] == Succeeded;
        request[ResultAt] = 0;
        *done = 0;
        if (ok) Call(generated::Villager_RunDailyUpdateOnce_addr);
        Hold(false);
        stage = ok ? Stage::Done : Stage::Failed;
        return ok ? Event::Finished : Event::Failed;
    }
    default: // 村に出たら、次のために戻す
        if (!InSelectRoom()) stage = Stage::Idle;
        return Event::None;
    }
}
} // namespace gohan::game::day_change
