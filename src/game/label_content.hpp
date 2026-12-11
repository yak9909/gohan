#pragma once
#include "game/panel_content.hpp"
#include "game/lyt/arc_layout.hpp"
#include <memory>
#include <string>
#include <vector>
namespace gohan::game {
// alert: 上限に届いた・足りない時の赤（箱と文字）。通常は水色の箱に濃い水色の文字。
struct LabelLine {
    std::string text; unsigned row = 0; bool alert = false;
    bool operator==(const LabelLine &o) const { return text == o.text && row == o.row && alert == o.alert; }
};
class LabelContent final : public PanelContent {
  public:
    static constexpr unsigned MaxChars = 24; // 1 箱の文字数の上限（文字の器はこの大きさで取る）
    bool Set(std::vector<LabelLine>);
    // 組み終えた箱の数と段が同じなら、出したまま文字と色だけ書き換えて並べ直す（出入りはやり直さない）。
    bool Retext(const std::vector<LabelLine> &);
    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override;
    void Draw() override;
    void Detach() override;
    void Reset() override;
    bool Empty() const { return !boxes_; }
  private:
    struct Box {
        lyt::ArcLayout layout;
        lyt::InOut motion;
        generated::NwLytTextBox *text = nullptr;
        generated::NwLytPicture *base = nullptr, *shadow = nullptr;
        float width = 0, bell_x = 0, bell_y = 0;
    };
    void Write(Box &, const LabelLine &);
    void Paint(Box &, bool alert);
    void Arrange();
    lyt::Arc arc_;
    std::unique_ptr<Box[]> boxes_;
    std::vector<LabelLine> lines_;
    unsigned built_ = 0;
};
}
