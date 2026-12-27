#include "game/card_native.hpp"

#ifdef __arm__
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#endif

namespace gohan::game::card {
Field HitText(const Identity &id, const HitTest &test) {
    if (!id.Own() || !id.neutral || !test.contains) return Field::None;
    constexpr const char *panes[] = {"T_vill_00", "T_plyr_00", "T_brth_00", "T_dream_00", "S_dream_00", "T_nmb_00", "S_nmb_00"};
    Field hit = Field::None;
    for (const char *name : panes) {
        if (!test.contains(test.context, name)) continue;
        const Field field = TextField(name);
        if (hit != Field::None && hit != field) return Field::None;
        hit = field;
    }
    return hit;
}
#ifdef __arm__
namespace {
using namespace generated;
constexpr std::uintptr_t OwnPassportVtable = 0x008E91EC;
constexpr std::uintptr_t PassportNeutral = 0x0025BBC0;
constexpr std::uintptr_t PaneContainsAddr = 0x004BE2A4;
constexpr unsigned PassportLayout = 2048 + 1212;
struct NativeHitContext {
    SsysMaLayoutNode *layout;
    alignas(8) AcnlUiPoint2 local;
};
bool Visible(const NwLytPane *pane) {
    // TextBox の祖先が非表示なら、見えていないページの文字を押せないようにする。
    for (unsigned depth = 0; pane && depth < 32; ++depth) {
        if (!memory::Readable(reinterpret_cast<std::uintptr_t>(pane), sizeof(*pane)) ||
            !(pane->flags & 1)) return false;
        pane = pane->parent;
    }
    return !pane;
}
bool Contains(void *context, const char *name) {
    auto &hit = *static_cast<NativeHitContext *>(context);
    const auto *text = reinterpret_cast<SsysMaLayoutNode_FindTextBox_t>(SsysMaLayoutNode_FindTextBox_addr)(hit.layout, name);
    if (!text || !Visible(&text->pane)) return false;
    return reinterpret_cast<int (*)(const void *, const AcnlUiPoint2 *)>(PaneContainsAddr)(&text->pane, &hit.local) != 0;
}
}
Field ReadNativeTextHit(const Identity &id, unsigned pixelX, unsigned pixelY) {
    if (!id.Own() || !id.neutral || pixelX >= 320 || pixelY >= 240 ||
        !memory::Readable(id.passport, PassportLayout + sizeof(SsysMaLayoutNode))) return Field::None;
    const auto *words = reinterpret_cast<const std::uint32_t *>(id.passport);
    if (words[0] != OwnPassportVtable || words[13] != PassportNeutral || words[14]) return Field::None;
    auto *layout = reinterpret_cast<SsysMaLayoutNode *>(id.passport + PassportLayout);
    if (!layout->root) return Field::None;
    NativeHitContext context{layout, {}};
    alignas(8) const AcnlUiPoint2 pixels{static_cast<float>(pixelX), static_cast<float>(pixelY)};
    reinterpret_cast<Layout_TransformTouchPixelsToLocal_t>(Layout_TransformTouchPixelsToLocal_addr)(layout, &pixels, &context.local);
    return HitText(id, {Contains, &context});
}
#else
Field ReadNativeTextHit(const Identity &, unsigned, unsigned) { return Field::None; }
#endif
bool Session::SameOwner(const Identity &id) const {
    return id.offline && owner_ && owner_ == id.localPlayer && (!id.displayedPlayer || id.displayedPlayer == owner_);
}
bool Session::Decide(Field field, const Identity &id, const RouteContract &contract) {
    if (phase_ != Phase::Idle || !id.Own() || !id.neutral ||
        field == Field::None || !contract.Complete()) return false;
    field_ = field;
    owner_ = id.localPlayer;
    phase_ = Phase::Requested;
    return true;
}
bool Session::Opened(std::uintptr_t child, const Identity &id) {
    if (phase_ != Phase::Requested || !child || !SameOwner(id)) return false;
    child_ = child;
    phase_ = Phase::Input;
    return true;
}
bool Session::CanCommit(std::uintptr_t child, const Identity &id, unsigned result) const {
    return phase_ == Phase::Input && !committed_ && child && child == child_ && SameOwner(id) && result == 1;
}
bool Session::TakeCommit(std::uintptr_t child, const Identity &id, unsigned result) {
    if (!CanCommit(child, id, result)) return false;
    committed_ = true;
    return true;
}
bool Session::Closed(std::uintptr_t child) {
    if (phase_ != Phase::Input || !child || child != child_) return false;
    child_ = 0;
    phase_ = Phase::Returning;
    return true;
}
bool Session::Returned(const Identity &id) {
    if (phase_ != Phase::Returning || !SameOwner(id) || !id.Own() || !id.neutral) return false;
    Reset();
    return true;
}
void Session::Reset() {
    phase_ = Phase::Idle;
    field_ = Field::None;
    owner_ = child_ = 0;
    committed_ = false;
}
} // namespace gohan::game::card


