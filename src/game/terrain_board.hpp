#pragma once
#include "game/dialog.hpp"
#include "game/lyt/common_button.hpp"
#include "game/lyt/scroll_bar.hpp"
#include "game/panel_content.hpp"
#include "game/terrain_assets.hpp"
#include "game/terrain_marks.hpp"
#include <array>
#include <memory>

// 地形エディターの下画面。何を出すかは View で渡し、見た目と動きだけを持つ。全部ゲームのスレッドで触る。
namespace gohan::game::terrain {
struct Target { // 触れる所
    enum Kind : std::uint8_t { None, Tab, Cell, Choice, Up, Down, Rail, Cancel, Decide };
    Kind kind = None;
    int index = 0;
    bool operator==(const Target &) const = default;
};
struct View {
    static constexpr unsigned Shown = 8;
    Map map{};
    std::uint64_t changed = 0; // 替えた区画
    std::array<Mark, MaxMarks> marks{}; // 建物の印
    unsigned mark_count = 0;
    int cell = -1;                         // 選んだ区画
    Tab tab = Tab::Fit;
    struct Item { int number = -1; bool operator==(const Item &) const = default; } items[Shown];
    int chosen = -1;         // 一覧の中の、選んだ物の位置
    lyt::ScrollKnob knob;    // 送りの棒
    float row = 0;           // 一番上の行（つまみを動かしている間は小数）
    unsigned percent = 0;    // 容量
    bool decide = true;      // 「けってい」を押せるか
    bool hand = false;       // 手のカーソル（ボタンで動かした時だけ）
    Target pressed;
};
Target HitTest(int x, int y); // 触れた所（PC でも試す）
float BarHeight(int y);                 // 画面の y を、送りの棒の座標（中心が 0、上が正）へ

class Board final : public PanelContent {
  public:
    void Prepare(std::shared_ptr<const Assets> assets) { assets_ = std::move(assets); failure_ = ""; }
    void Set(const View &view) { view_ = view; }
    void Decided(Target target); // 決めた動き
    game::Dialog &Dialog() { return dialog_; } // 確認の窓
    bool Live() const { return built_ && shown_ && frame_ >= Slide; }
    const char *Failure() const { return failure_; }

    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override { return !shown_ && frame_ >= Slide; }
    void Draw() override;
    void Detach() override;
    void Reset() override;

  private:
    static constexpr unsigned Slide = 12; // 出入りのフレーム
    PanelBuild Fail(const char *why) { failure_ = why; return PanelBuild::Failed; }
    generated::NwLytPane *Find(const char *format, int index = 0);
    generated::NwLytPicture *Picture(const char *format, int index = 0) { return reinterpret_cast<generated::NwLytPicture *>(Find(format, index)); }
    void Place(const char *format, int index, float x, float y, float w, float h); // 左上の画素で置く（親は画面の中心から動かない組）
    bool Arrow(const char *format, int index, int number, float x, float y, float acre); // 流れの矢印。無い区画なら偽
    void Text(const char *name, const char *text);
    void Apply();
    void Animate();
    std::shared_ptr<const Assets> assets_;
    enum ButtonId : unsigned { No, Ok, Buttons };
    lyt::Arc arc_, button_arc_, scroll_arc_;
    lyt::ScrollBar scroll_;
    lyt::CommonButton buttons_[Buttons];
    lyt::ArcLayout main_;
    game::Dialog dialog_;
    View view_, applied_;
    bool applied_valid_ = false, built_ = false, shown_ = false;
    unsigned frame_ = 0, time_ = 0;
    const char *failure_ = "";
};
} // namespace gohan::game::terrain
