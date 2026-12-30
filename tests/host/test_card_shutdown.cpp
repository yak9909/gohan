#include "features/passport/passport.hpp"
#include "core/frame.hpp"
#include "game/card_edit.hpp"
#include "game/card_shutdown.hpp"
#include "game/card_lifecycle.hpp"
#include "game/hook_batch.hpp"
#include "game/bottom_screen.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <utility>

using namespace gohan;
namespace {
bool routeReady = true, installed = false, stopping = false, frames = false, paused = false;
bool requested = false;
bool refuseDrain = false, forced = false, callbackObserved = false, exitOnWire = false;
unsigned wires = 0, requests = 0, stops = 0, steps = 0, drainSteps = 0, waits = 0, pauseCalls = 0;
unsigned drainAfter = 3, finishes = 0, locks = 0, unlocks = 0, lockWaits = 0, clearAfter = 0, finishCalls = 0;
void Reset() {
    assert(!installed);
    core::frame::Global().Reset();
    routeReady = true; installed = stopping = frames = paused = refuseDrain = forced = requested = false;
    wires = requests = stops = steps = drainSteps = waits = pauseCalls = 0;
    drainAfter = 3; finishes = locks = unlocks = lockWaits = clearAfter = finishCalls = 0; callbackObserved = exitOnWire = false;
}
bool Pause() { ++pauseCalls; const bool resume = !paused; paused = true; return resume; }
void Resume(bool resume) { if (resume) paused = false; }
const game::HookBackend backend{nullptr, Pause, Resume, nullptr, nullptr, nullptr};
bool AlreadyStopped() { return paused; }
void Lock() { assert(!paused); paused = true; ++locks; }
void Unlock() { assert(paused); paused = false; ++unlocks; }
unsigned Active() { assert(paused); return (callbackObserved ? 1u : 0u) + game::card::ActiveCallbacks(); }
void StopWait() {
    assert(!paused); ++lockWaits;
    if (clearAfter && lockWaits >= clearAfter) callbackObserved = false;
}
void FinishOnce() { assert(paused); ++finishCalls; }
const game::card::StopBackend stopBackend{AlreadyStopped, Lock, Unlock, Active, StopWait};
void AssertRemoved() {
    const auto n = steps + drainSteps;
    core::frame::Global().Dispatch();
    assert(steps + drainSteps == n);
}
template<std::size_t I> void Dummy() { (void)I; }
template<std::size_t... I> void Fill(std::index_sequence<I...>) {
    ((void) (assert(core::frame::Global().Add(Dummy<I>).result == core::frame::Result::Queued)), ...);
}
}
namespace gohan::game {
const HookBackend &NativeHookBackend() { return backend; }
void BottomScreenWait(unsigned milliseconds) {
    assert(milliseconds > 0);
    assert(stopping); // 終了待ちより前から保存と新規選択を止める。
    assert(++waits <= 300); // フレームが進まなくても無制限に待たない。
    if (frames) core::frame::Global().Dispatch();
}
}
namespace gohan::game::card {
bool FinishStopped(void (*finish)()) {
    assert(finish);
    ++finishes;
    return FinishStoppedWith(stopBackend, finish);
}
bool EditWire() {
    ++wires; installed = routeReady; stopping = requested = false;
    if (exitOnWire) features::passport::StopForExit();
    return routeReady;
}
bool EditSetEnabled(bool enabled) {
    if (stopping) return false;
    requested = enabled; return true;
}
bool EditEnabledRequested() { return requested && !stopping; }
void EditRequestStop() { if (stopping) return; stopping = true; requested = false; ++requests; }
void EditStep(bool) { assert(installed && !stopping); ++steps; }
bool EditStop() { assert(installed && stopping); ++drainSteps; return !refuseDrain && drainSteps >= drainAfter; }
void EditShutdown() {
    assert(installed && paused);
    // 本物のadapterは、排出できなくても所有窓を取消側へ移し後始末する契約。
    forced = !drainSteps || refuseDrain || drainSteps < drainAfter;
    ++stops; installed = false;
}
}
namespace gohan::ui::bottom_screen_lease {
LeaseStatus Status() { return {}; }
}
namespace {
void StopBoundary() {
    using game::card::FinishStoppedWith;
    using game::card::StopAttempts;
    assert(!game::card::ActiveCallbacks());
    {
        game::card::CallbackScope outer;
        assert(game::card::ActiveCallbacks() == 1);
        { game::card::CallbackScope inner; assert(game::card::ActiveCallbacks() == 2); }
        assert(game::card::ActiveCallbacks() == 1);
    }
    assert(!game::card::ActiveCallbacks());
    Reset(); assert(FinishStoppedWith(stopBackend, FinishOnce));
    assert(!paused && locks == 1 && unlocks == 1 && lockWaits == 0 && finishCalls == 1);
    Reset(); callbackObserved = true; clearAfter = 2;
    assert(FinishStoppedWith(stopBackend, FinishOnce));
    assert(!paused && locks == 3 && unlocks == 3 && lockWaits == 2 && finishCalls == 1);
    Reset(); callbackObserved = true;
    assert(!FinishStoppedWith(stopBackend, FinishOnce));
    assert(!paused && locks == StopAttempts && unlocks == StopAttempts && lockWaits == StopAttempts - 1 && finishCalls == 1);
    Reset(); paused = true;
    assert(FinishStoppedWith(stopBackend, FinishOnce));
    assert(paused && !locks && !unlocks && !lockWaits && finishCalls == 1);
    Reset(); paused = true; callbackObserved = true;
    assert(!FinishStoppedWith(stopBackend, FinishOnce));
    assert(paused && !locks && !unlocks && !lockWaits && finishCalls == 1);
}
void ToggleEntry() {
    Reset();
    const auto &feature = features::passport::Feature();
    const auto bindings = features::passport::Bindings();
    assert(bindings.size() == 1);
    const auto &patch = bindings[0].patch;
    assert(bindings[0].behavior == menu::Behavior::State);
    assert(patch.set(true) == menu::Result::NotReady && !patch.is_active());
    assert(feature.Wire() && !patch.is_active());
    assert(patch.set(true) == menu::Result::Ok && patch.is_active());
    assert(patch.set(false) == menu::Result::Ok && !patch.is_active());
    assert(!stopping && requests == 0);
    assert(patch.set(true) == menu::Result::Ok && patch.is_active());
    feature.Shutdown();
    assert(!patch.is_active() && patch.set(true) == menu::Result::NotReady && !requested);
    AssertRemoved();
}
void Run(bool dispatchFrames, bool noDrain) {
    Reset(); frames = dispatchFrames; refuseDrain = noDrain;
    const auto &feature = features::passport::Feature();
    assert(feature.Wire());
    core::frame::Global().Dispatch();
    assert(steps == 1 && installed);
    feature.Shutdown();
    assert(requests >= 1 && stops == 1 && finishes == 1 && !installed && !paused);
    assert(waits <= 300 && pauseCalls == 0);
    if (!dispatchFrames) assert(drainSteps == 0 && forced);
    else if (noDrain) assert(drainSteps > 0 && forced);
    else assert(drainSteps >= drainAfter && !forced);
    AssertRemoved();
    const auto calls = requests + stops + waits + pauseCalls + finishes;
    feature.Shutdown(); // 終了がもう一度呼ばれても新しい要求・待機・解除は行わない。
    AssertRemoved(); assert(requests + stops + waits + pauseCalls + finishes == calls);
}
void ExitNotice(bool observed) {
    Reset(); callbackObserved = observed;
    const auto &feature = features::passport::Feature();
    assert(feature.Wire());
    core::frame::Global().Dispatch();
    features::passport::StopForExit(); // ゲーム側のフレームはもう進まない。
    assert(requests >= 1 && waits == 0 && drainSteps == 0 && stops == 1 && finishes == 1 && forced && !installed);
    AssertRemoved();
    const auto calls = requests + stops + waits + finishes;
    features::passport::StopForExit();
    feature.Shutdown(); // 終了通知と通常終了が重なっても二度解除しない。
    assert(requests + stops + waits + finishes == calls);
    assert(!feature.Wire()); // 終了通知後の再導入は禁止。
}
void ExitFromEarlierCallback() { features::passport::StopForExit(); }
void StaleSnapshot() {
    Reset();
    const auto &feature = features::passport::Feature();
    assert(feature.Wire());
    assert(core::frame::Global().Add(ExitFromEarlierCallback, 119).result == core::frame::Result::Queued);
    core::frame::Global().Dispatch();
    // Removeの反映前のactive一覧には後続passport Stepが残っている。
    // 終了済みのgateにより、停止後のEditStepもEditStopも呼ばない。
    assert(steps == 0 && drainSteps == 0 && stops == 1 && finishes == 1 && !installed && waits == 0);
    assert(core::frame::Global().Remove(ExitFromEarlierCallback).result == core::frame::Result::Queued);
    AssertRemoved();
    feature.Shutdown(); assert(stops == 1);
}
void ExitDuringWire() {
    Reset(); exitOnWire = true;
    const auto &feature = features::passport::Feature();
    assert(!feature.Wire()); // 起動中の終了通知を優先する。
    assert(wires == 1 && requests == 1 && stops == 1 && finishes == 1 && !installed);
    assert(waits <= 32 && drainSteps == 0 && steps == 0);
    AssertRemoved();
    feature.Shutdown(); features::passport::StopForExit();
    assert(stops == 1 && !feature.Wire());
}
void WireFailure() {
    const auto &feature = features::passport::Feature();
    Reset(); routeReady = false;
    assert(!feature.Wire() && wires == 1 && stops == 0 && !installed);
    // 次の起動の戻しが待ち続けないよう、使えないと答える。
    assert(features::passport::Bindings()[0].patch.set(true) == menu::Result::Unsupported && !requested);
    feature.Shutdown(); assert(stops == 0);
    Reset(); Fill(std::make_index_sequence<core::limits::FrameSteps>{});
    assert(!feature.Wire() && wires == 1 && stops == 1 && !installed);
    AssertRemoved(); feature.Shutdown(); assert(stops == 1);
}
}
int main(int argc, char **argv) {
    // 実EXIT通知は再Wireを拒否するため、各シナリオを別プロセスで実行する。
    if (argc == 2) {
        if (!std::strcmp(argv[1], "exit")) ExitNotice(false);
        else if (!std::strcmp(argv[1], "active-exit")) ExitNotice(true);
        else if (!std::strcmp(argv[1], "stale")) StaleSnapshot();
        else if (!std::strcmp(argv[1], "wire-exit")) ExitDuringWire();
        else return 2;
    } else {
        StopBoundary();
        ToggleEntry();
        Run(true, false); // 普通のフレーム排出。
        Run(false, false); // 入力のままフレームが一度も進まない。
        Run(true, true); // フレームありだが終了条件を満たさない窓。
        WireFailure();
    }
    std::puts("passport shutdown entry (fakes): ok");
}