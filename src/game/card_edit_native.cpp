#include "game/card_edit.hpp"
#include "game/card_register.hpp"
#include "game/card_dream.hpp"
#include "game/card_country.hpp"
#include "game/card_touch.hpp"
#include "game/card_shutdown.hpp"
#include "game/card_lifecycle.hpp"
#include "core/signal.hpp"
#ifdef __arm__
#include "game/memory.hpp"
#endif
#include "game/clock.hpp"
#include "game/player.hpp"
#include "game/card_owner.hpp"

namespace gohan::game::card {
namespace {
Editor editor;
core::Signal stopping;
bool Stopping() { return stopping.Get(); }
bool registerReady = false, dreamReady = false, countryReady = false, touchReady = false, blocked = false, draining = false, cardAbortPending = false;
constexpr unsigned Bit(Field field) { return 1u << static_cast<unsigned>(field); }
bool RoutesBusy() { return (registerReady && registration::Busy()) || (dreamReady && dream::Busy()) || (countryReady && country::Busy()); }
// 画面を受け渡す途中でもセーブ先が同じ本人か毎回照合する。
bool SameOwner(std::uintptr_t owner) {
    return !Stopping() && EditingEnabled() && !blocked && owner &&
#ifdef __arm__
           owner_check::Local() == owner &&
#else
           reinterpret_cast<std::uintptr_t>(player::LocalSave()) == owner &&
#endif
           (editor.State() == EditState::Idle || touch::Healthy());
}
Field Select(std::uintptr_t &owner) {
    if (Stopping() || !EditingEnabled() || blocked || RoutesBusy()) return Field::None;
    return touch::TakeSelection(owner);
}
bool Available(Field field, std::uintptr_t owner) {
    if (Stopping() || !EditingEnabled() || RoutesBusy()) return false;
    if (field == Field::Dream) return dreamReady && dream::CanBegin(owner);
    if (field == Field::Country) return countryReady && country::CanBegin(owner);
    return registerReady && registration::Supports(field);
}
bool Close() { return !Stopping() && EditingEnabled() && touch::BeginClose(); }
EditPoll Closed() {
    if (touch::Closed()) return EditPoll::Finished;
    return touch::Healthy() ? EditPoll::Pending : EditPoll::Failed;
}
bool OpenInput(Field field, std::uintptr_t owner) {
    if (Stopping() || !EditingEnabled()) return false;
    if (field == Field::Dream) return dream::Begin(owner);
    if (field == Field::Country) return country::Begin(owner);
    return registration::Begin(field, owner);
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
    if (field == Field::Dream) return Convert(dream::Step());
    if (field == Field::Country) return Convert(country::Step());
    return Convert(registration::Step());
}
EditPoll OpenCard() {
    if (Stopping() || !EditingEnabled()) return EditPoll::Failed;
    if (RoutesBusy()) return EditPoll::Pending;
    if (touch::BeginReturn()) return EditPoll::Finished;
    return touch::Healthy() ? EditPoll::Pending : EditPoll::Failed;
}
EditPoll Returned() {
    if (touch::Returned()) return EditPoll::Finished;
    return touch::Healthy() ? EditPoll::Pending : EditPoll::Failed;
}
void AbortInput(Field field) {
    if (field == Field::Dream) dream::Abort();
    else if (field == Field::Country) country::Abort();
    else registration::Abort();
}
void FlushCardAbort() {
    // 国籍一覧は純正メニューリストに載らない。表示の解放より先にカードを再生成しない。
    if (cardAbortPending && !(countryReady && country::Busy())) {
        if (touchReady) touch::Abort();
        cardAbortPending = false;
    }
}
void AbortCard() { cardAbortPending = true; FlushCardAbort(); }
const EditBackend backend{Select, Available, SameOwner, Close, Closed, OpenInput, Poll, OpenCard, Returned, AbortInput, AbortCard};
void DrainInputs() {
    if (registerReady && registration::Busy()) registration::Step();
    if (dreamReady && dream::Busy()) dream::Step();
    if (countryReady && country::Busy()) country::Step();
}
} // namespace
bool EditWire() {
    editingRequested.Set(false); editingActive.Set(false); editingCancel.Set(false); editingStopped.Set(false);
    draining = cardAbortPending = false;
    stopping.Set(false);
    editor.Reset();
    registerReady = registration::Wire();
    dreamReady = dream::Wire();
    countryReady = country::Wire();
    touchReady = (registerReady || dreamReady || countryReady) && touch::Wire();
    if (!touchReady) { FinishStopped(EditShutdown); return false; }
    unsigned mask = 0;
    if (registerReady) for (auto field : {Field::Town, Field::Player, Field::Birthday, Field::RegistrationDate})
        if (registration::Supports(field)) mask |= Bit(field);
    if (dreamReady) mask |= Bit(Field::Dream);
    if (countryReady) mask |= Bit(Field::Country);
    if (!mask || Stopping()) { FinishStopped(EditShutdown); return false; }
    touch::SetAvailable(mask);
    return true;
}
bool EditSetEnabled(bool enabled) {
    if (enabled && Stopping()) return false;
    if (!enabled) editingCancel.Set(); // 一瞬のOFFも次のフレームに伝える。
    editingRequested.Set(enabled);
    return true;
}
bool EditEnabledRequested() { return !Stopping() && editingRequested.Get(); }
void EditStep(bool inputBlocked) {
    if (!touchReady || Stopping()) return;
    blocked = inputBlocked;
    if (editingCancel.Get() || !editingRequested.Get()) {
        // 初期OFFでは所有した演出も画面もないので何もしない。
        if (editingActive.Take()) draining = true;
        editingCancel.Take(); // 受付を止めてからラッチを消す。
    }
    if (draining) {
        // 永久停止と違いフックは維持。実際に所有された入力とタブを通常の取消で返す。
        editor.Reset();
        if (registerReady && registration::Busy()) registration::Abort();
        if (dreamReady && dream::Busy()) dream::Abort();
        if (countryReady && country::Busy()) country::Abort();
        DrainInputs();
        AbortCard();
        const bool displayRestored = !dreamReady || dream::RestoreDisplay();
        draining = RoutesBusy() || touch::Busy() || !displayRestored;
        if (draining) return;
    }
    if (!editingRequested.Get() || editingCancel.Get() || Stopping()) return;
    editingActive.Set();
    if (!EditingEnabled()) return;
    if (blocked && editor.State() == EditState::Idle) AbortCard();
    // 取消で所有者を失った場合も、開始した子の後始末だけは継続する。
    if (editor.State() != EditState::Input) { DrainInputs(); FlushCardAbort(); }
    if (dreamReady && !blocked && editor.State() == EditState::Idle && !RoutesBusy()) dream::RefreshDisplay();
    editor.Step(backend);
}
void EditRequestStop() {
    if (!stopping.RaiseOnce()) return;
    editingStopped.Set();
    EditSetEnabled(false);
    editingActive.Set(false);
    registration::RequestShutdown();
    dream::RequestShutdown();
    country::RequestShutdown();
    touch::RequestShutdown();
}
bool EditStop() {
    EditRequestStop();
    // Beginが途中で失敗しても、純正子だけがBusyのまま残る場合がある。Editorの状態で判断しない。
    editor.Reset();
    if (registerReady && registration::Busy()) registration::Abort();
    if (dreamReady && dream::Busy()) dream::Abort();
    if (countryReady && country::Busy()) country::Abort();
    if (touchReady) AbortCard();
    const bool displayRestored = !dreamReady || dream::RestoreDisplay();
    DrainInputs();
    FlushCardAbort();
    return !RoutesBusy() && (!touchReady || !touch::Busy()) && displayRestored;
}
void EditShutdown() {
    EditRequestStop();
    editor.Reset();
#ifdef __arm__
    memory::BeginFrame(); // 止めた時点でメモリ範囲を引き直す。
#endif
    // 停止済み。通常フレーム排出が間に合わなくても各担当が所有中の入力を非保存化し、解除まで行う。
    if (countryReady) country::Shutdown();
    if (dreamReady) dream::Shutdown();
    if (registerReady) registration::Shutdown();
    if (touchReady) touch::Shutdown();
    touchReady = countryReady = dreamReady = registerReady = false;
    blocked = draining = cardAbortPending = false;
}
} // namespace gohan::game::card
