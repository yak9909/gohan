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
    // 結び直すと初めから。second は、同じ動きを一緒に掛けるもう 1 つのグループ。
    bool Bind(ArcLayout &, const char *group, float frame = 0.0f, const char *second = nullptr);
    void Unbind();
    bool Step(); // 結んでいて、まだ終わっていなければ 1 フレーム進める
    bool Done() const;
    void Reverse(); // 今のコマから初めへ逆に動かす
    void Hold();    // 結んだまま今のコマで止める
    void Seek(float frame);
    float Last() const { return made_ && anim_.total_frames > 0 ? anim_.total_frames - 1 : 0; } // 最後のコマ
    void Apply();   // 時間を進めずに、今のコマの値をペインへ書く（外す直前に見た目を確定する）
    bool Bound() const { return layout_ != nullptr; }
    bool Loaded() const { return made_; }
    void Reset(); // Layout より先に外す。
  private:
    alignas(8) generated::UiAnim anim_{};
    generated::SsysMaLayoutNode *layout_ = nullptr;
    void *group_ = nullptr, *second_ = nullptr;
    bool made_ = false, hold_ = false;
};
} // namespace gohan::game::lyt
