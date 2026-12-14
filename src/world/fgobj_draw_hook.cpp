#include "world/fgobj_draw_hook.hpp"
#include "world/frame_order.hpp"
#include "core/frame.hpp"
#include "game/draw_slots.hpp"
#include "game/fgobj_tint.hpp"
#include <array>
namespace gohan::world {
namespace {
struct Entry { const void *owner = nullptr; FgobjDrawHook::Where where{}; FgobjDrawHook::Draw draw = nullptr; void *data = nullptr; };
std::array<Entry, 4> entries;
const void *tint_owner = nullptr;
game::draw::Pair pair;
bool wired = false, registered = false;
void Deliver(std::uintptr_t ctx, FgobjDrawHook::Where where) {
    for (auto e : entries) if (e.owner && e.where == where) e.draw(ctx, e.data);
}
void First(std::uintptr_t ctx, std::uintptr_t data) {
    bool over = false;
    for (auto e : entries) over = over || (e.owner && e.where == FgobjDrawHook::Where::OverGround);
    if (over) {
        game::draw::DrawGroundFirst(ctx, data);
        Deliver(ctx, FgobjDrawHook::Where::OverGround);
    }
    Deliver(ctx, FgobjDrawHook::Where::Before);
    game::draw::Original0()(ctx, data);
    Deliver(ctx, FgobjDrawHook::Where::After);
}
void Second(std::uintptr_t ctx, std::uintptr_t data) {
    Deliver(ctx, FgobjDrawHook::Where::BeforeLayer1);
    game::draw::Original1()(ctx, data);
}
void Step() {
    const auto slots = game::draw::CurrentSlots();
    if (pair.Owner() && !pair.Matches(slots)) pair.Abandon();
    bool any = false;
    for (auto e : entries) any = any || e.owner;
    if (any && slots.owner) {
        pair.Install(slots, reinterpret_cast<std::uintptr_t>(game::draw::Original0()),
            reinterpret_cast<std::uintptr_t>(game::draw::Original1()),
            reinterpret_cast<std::uintptr_t>(&First), reinterpret_cast<std::uintptr_t>(&Second));
    } else if (!any && pair.Restore()) {
        const auto removed = core::frame::Global().Remove(Step);
        if (removed.result == core::frame::Result::Queued || removed.result == core::frame::Result::Unchanged)
            registered = false;
    }
}
bool Register() {
    if (registered) return true;
    const auto r = core::frame::Global().Add(Step, order::Draw);
    registered = r.result == core::frame::Result::Queued || r.result == core::frame::Result::Unchanged;
    return registered;
}
bool Wire() { wired = game::draw::Wire(); return wired; }
void Shutdown() {
    game::draw::Suspend();
    entries = {};
    if (tint_owner) { game::fgobj_tint::Clear(); tint_owner = nullptr; }
    // このサービスのラッパーは静的寿命。他者が保持していても呼び出し先を失わない。
    Step();
    game::draw::Unwire(); wired = false;
    game::draw::Resume();
}
}
bool FgobjDrawHook::Available() { return wired && game::draw::CurrentSlots().owner; }
bool FgobjDrawHook::Add(const void *owner, Where where, Draw draw, void *data) {
    if (!owner || !draw || !Available()) return false;
    Entry *entry = nullptr;
    for (auto &e : entries) if (e.owner == owner) { entry = &e; break; }
    if (!entry) for (auto &e : entries) if (!e.owner) { entry = &e; break; }
    // 満杯なら、既存の利用者のフックも新しい場面の欄も変更しない。
    if (!entry) return false;
    auto slots = game::draw::CurrentSlots();
    if (pair.Owner() && !pair.Matches(slots)) pair.Abandon();
    if (!pair.Install(slots, reinterpret_cast<std::uintptr_t>(game::draw::Original0()),
        reinterpret_cast<std::uintptr_t>(game::draw::Original1()),
        reinterpret_cast<std::uintptr_t>(&First), reinterpret_cast<std::uintptr_t>(&Second))) return false;
    if (!Register()) { pair.Restore(); return false; }
    *entry = {owner, where, draw, data};
    return true;
}
void FgobjDrawHook::Remove(const void *owner) {
    for (auto &e : entries) if (e.owner == owner) e = {};
    Step();
}
bool FgobjDrawHook::Tint(const void *owner, const std::uint8_t *kinds, const Colour (&colours)[3]) {
    if (!owner || !wired || (tint_owner && tint_owner != owner)) return false;
    game::fgobj_tint::Style styles[3];
    for (unsigned i = 0; i < 3; ++i) styles[i] = {colours[i].rgb, colours[i].strength};
    if (!game::fgobj_tint::Set(kinds, styles)) return false;
    tint_owner = owner;
    return true;
}
void FgobjDrawHook::ClearTint(const void *owner) {
    if (!owner || tint_owner != owner) return;
    game::fgobj_tint::Clear();
    tint_owner = nullptr;
}
const core::Feature &FgobjDrawHook::Feature() {
    static const core::Feature f{"fgobj_draw", Wire, Shutdown, core::ShutdownStage::DrawHooks}; return f;
}
}
