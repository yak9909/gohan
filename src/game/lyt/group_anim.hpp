#pragma once
#include "game/lyt/arc_layout.hpp"

namespace gohan::game::lyt {
// Layout の 1 つのグループへ結んで動かすアニメ。終わっても外さない（最後のコマのまま残す）。
// 絵の差し替えを含むアニメは、外すと材質の元の絵へ戻るため。
class GroupAnim {
  public:
    GroupAnim() = default;
    GroupAnim(const GroupAnim &) = delete;
    GroupAnim &operator=(const GroupAnim &) = delete;
    ~GroupAnim() { Reset(); }
    bool Load(Arc &, const char *name);
    bool Bind(ArcLayout &, const char *group, float frame = 0.0f); // 結び直すと初めから
    void Unbind();
    bool Step(); // 結んでいて、まだ終わっていなければ 1 フレーム進める
    bool Done() const;
    bool Bound() const { return layout_ != nullptr; }
    void Reset(); // Layout より先に外す。
  private:
    generated::UiAnim anim_{};
    generated::SsysMaLayoutNode *layout_ = nullptr;
    void *group_ = nullptr;
    bool made_ = false;
};
} // namespace gohan::game::lyt
