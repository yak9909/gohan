#include "game/card_edit.hpp"
#include "game/card_register.hpp"
#include "game/card_dream.hpp"
#include "game/card_touch.hpp"
#include "game/card_shutdown.hpp"
#include "core/signal.hpp"
#ifdef __arm__
#include "game/memory.hpp"
#endif
#include "game/clock.hpp"
#include "game/player.hpp"

namespace gohan::game::card {
namespace {
Editor editor;
core::Signal stopping;
bool Stopping() { return stopping.Get(); }
bool registerReady = false, dreamReady = false, touchReady = false, blocked = false;
constexpr unsigned Bit(Field field) { return 1u << static_cast<unsigned>(field); }
bool RoutesBusy() { return (registerReady && registration::Busy()) || (dreamReady && dream::Busy()); }
// 画面を受け渡す途中でもセーブ先が同じ本人か毎回照合する。
bool SameOwner(std::uintptr_t owner) {
    return !Stopping() && !blocked && owner && clock::Offline() &&
           reinterpret_cast<std::uintptr_t>(player::LocalSave()) == owner &&
           (editor.State() == EditState::Idle || touch::Healthy());
}
Field Select(std::uintptr_t &owner) {
    if (Stopping() || blocked || RoutesBusy()) return Field::None;
    return touch::TakeSelection(owner);
}
bool Available(Field field, std::uintptr_t owner) {
    if (Stopping() || RoutesBusy()) return false;
    if (field == Field::Dream) return dreamReady && dream::CanBegin(owner);
    return registerReady && registration::Supports(field);
}
bool Close() { return !Stopping() && touch::BeginClose(); }
EditPoll Closed() {
    if (touch::Closed()) return EditPoll::Finished;
    return touch::Healthy() ? EditPoll::Pending : EditPoll::Failed;
}
bool OpenInput(Field field, std::uintptr_t owner) {
    return !Stopping() && (field == Field::Dream ? dream::Begin(owner) : registration::Begin(field, owner));
}
template<class T> EditPoll Convert(T result) {
    switch (result) {
    case T::Pending: return EditPoll::Pending;
    case T::Finished: return EditPoll::Finished;
    case T::Failed: return EditPoll::Failed;
    }
    return EditPoll::Failed;
}
EditPoll Poll(Field field) {
    return field == Field::Dream ? Convert(dream::Step()) : Convert(registration::Step());
}
EditPoll OpenCard() {
    if (Stopping()) return EditPoll::Failed;
    if (RoutesBusy()) return EditPoll::Pending;
    if (touch::BeginReturn()) return EditPoll::Finished;
    return touch::Healthy() ? EditPoll::Pending : EditPoll::Failed;
}
EditPoll Returned() {
    if (touch::Returned()) return EditPoll::Finished;
    return touch::Healthy() ? EditPoll::Pending : EditPoll::Failed;
}
void AbortInput(Field field) {
    if (field == Field::Dream) dream::Abort(); else registration::Abort();
}
void AbortCard() { touch::Abort(); }
const EditBackend backend{Select, Available, SameOwner, Close, Closed, OpenInput, Poll, OpenCard, Returned, AbortInput, AbortCard};
void DrainInputs() {
    if (registerReady && registration::Busy()) registration::Step();
    if (dreamReady && dream::Busy()) dream::Step();
}
} // namespace
bool EditWire() {
    stopping.Set(false);
    editor.Reset();
    registerReady = registration::Wire();
    dreamReady = dream::Wire();
    touchReady = (registerReady || dreamReady) && touch::Wire();
    if (!touchReady) { FinishStopped(EditShutdown); return false; }
    unsigned mask = 0;
    if (registerReady) for (auto field : {Field::Town, Field::Player, Field::Birthday})
        if (registration::Supports(field)) mask |= Bit(field);
    if (dreamReady) mask |= Bit(Field::Dream);
    if (!mask || Stopping()) { FinishStopped(EditShutdown); return false; }
    touch::SetAvailable(mask);
    return true;
}
void EditStep(bool inputBlocked) {
    if (!touchReady || Stopping()) return;
    blocked = inputBlocked;
    if (blocked && editor.State() == EditState::Idle) touch::Abort();
    // 取消で所有者を失った場合も、開始した子の後始末だけは継続する。
    if (editor.State() != EditState::Input) DrainInputs();
    editor.Step(backend);
}
void EditRequestStop() {
    if (!stopping.RaiseOnce()) return;
    registration::RequestShutdown();
    dream::RequestShutdown();
    touch::RequestShutdown();
}
bool EditStop() {
    EditRequestStop();
    // Beginが途中で失敗しても、純正子だけがBusyのまま残る場合がある。Editorの状態で判断しない。
    editor.Reset();
    if (registerReady && registration::Busy()) registration::Abort();
    if (dreamReady && dream::Busy()) dream::Abort();
    if (touchReady) touch::Abort();
    DrainInputs();
    return !RoutesBusy() && (!touchReady || !touch::Busy());
}
void EditShutdown() {
    EditRequestStop();
    editor.Reset();
#ifdef __arm__
    memory::BeginFrame(); // 止めた時点でメモリ範囲を引き直す。
#endif
    // 停止済み。通常フレーム排出が間に合わなくても各担当が所有中の入力を非保存化し、解除まで行う。
    if (dreamReady) dream::Shutdown();
    if (registerReady) registration::Shutdown();
    if (touchReady) touch::Shutdown();
    touchReady = dreamReady = registerReady = false;
    blocked = false;
}
} // namespace gohan::game::card
