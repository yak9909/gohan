#include "game/lyt/group_anim.hpp"

namespace gohan::game::lyt {
using namespace generated;
#define CALL(name) reinterpret_cast<name##_t>(name##_addr)
namespace {
constexpr std::uint8_t ReverseFlag = 2;
}
bool GroupAnim::Load(Arc &arc, const char *name) {
    if (made_ || !arc.Ready() || !name) return false;
    CALL(UiAnim_Ctor)(&anim_);
    made_ = true;
    return CALL(UiAnim_Load)(&anim_, name, arc.Reader());
}
bool GroupAnim::Bind(ArcLayout &layout, const char *group, float frame, const char *second) {
    if (!made_ || !layout.Ready() || !group) return false;
    Unbind();
    void *found = CALL(SsysMaLayoutNode_FindGroup)(layout.Node(), group);
    void *other = second ? CALL(SsysMaLayoutNode_FindGroup)(layout.Node(), second) : nullptr;
    if (!found || (second && !other)) return false;
    layout_ = layout.Node();
    group_ = found;
    second_ = other;
    CALL(vc_ACSYSTEM_DATA1)(layout_, &anim_, group_, false);
    if (second_) CALL(vc_ACSYSTEM_DATA1)(layout_, &anim_, second_, false);
    CALL(UiAnim_SetFrame)(&anim_, frame);
    anim_.flags &= std::uint8_t(~ReverseFlag);
    return true;
}
void GroupAnim::Unbind() {
    if (layout_) {
        CALL(vc_DATA3)(layout_, &anim_, group_, false);
        if (second_) CALL(vc_DATA3)(layout_, &anim_, second_, false);
    }
    layout_ = nullptr;
    group_ = second_ = nullptr;
    hold_ = false;
}
bool GroupAnim::Step() {
    if (!layout_ || hold_ || Done()) return false;
    CALL(UiAnim_Step)(&anim_);
    return true;
}
void GroupAnim::Reverse() {
    anim_.flags |= ReverseFlag;
    hold_ = false;
}
void GroupAnim::Hold() { hold_ = true; }
void GroupAnim::Seek(float frame) {
    if (made_) CALL(UiAnim_SetFrame)(&anim_, frame);
}
void GroupAnim::Apply() {
    if (layout_) CALL(nw_lyt_Layout_AnimatePanes)(reinterpret_cast<std::uint8_t *>(layout_) + 16, layout_->animation_flags);
}
bool GroupAnim::Done() const { return !layout_ || CALL(UiAnim_IsFinished)(&anim_); }
void GroupAnim::Reset() {
    Unbind();
    if (made_) CALL(UiAnim_Dtor)(&anim_);
    made_ = false;
}
#undef CALL
} // namespace gohan::game::lyt
