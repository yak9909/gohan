#include "game/lyt/group_anim.hpp"

namespace gohan::game::lyt {
using namespace generated;
#define CALL(name) reinterpret_cast<name##_t>(name##_addr)
bool GroupAnim::Load(Arc &arc, const char *name) {
    if (made_ || !arc.Ready() || !name) return false;
    CALL(UiAnim_Ctor)(&anim_);
    made_ = true;
    return CALL(UiAnim_Load)(&anim_, name, arc.Reader());
}
bool GroupAnim::Bind(ArcLayout &layout, const char *group, float frame) {
    if (!made_ || !layout.Ready() || !group) return false;
    Unbind();
    void *found = CALL(SsysMaLayoutNode_FindGroup)(layout.Node(), group);
    if (!found) return false;
    layout_ = layout.Node();
    group_ = found;
    CALL(vc_ACSYSTEM_DATA1)(layout_, &anim_, group_, false);
    CALL(UiAnim_SetFrame)(&anim_, frame);
    return true;
}
void GroupAnim::Unbind() {
    if (layout_) CALL(vc_DATA3)(layout_, &anim_, group_, false);
    layout_ = nullptr;
    group_ = nullptr;
}
bool GroupAnim::Step() {
    if (!layout_ || Done()) return false;
    CALL(UiAnim_Step)(&anim_);
    return true;
}
bool GroupAnim::Done() const { return !layout_ || CALL(UiAnim_IsFinished)(&anim_); }
void GroupAnim::Reset() {
    Unbind();
    if (made_) CALL(UiAnim_Dtor)(&anim_);
    made_ = false;
}
#undef CALL
} // namespace gohan::game::lyt
