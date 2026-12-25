#pragma once
#include "game/grass_assets.hpp"
#include "game/grass_rules.hpp"
#include "game/lyt/common_button.hpp"
#include "game/lyt/scroll_bar.hpp"
#include "game/panel_content.hpp"
#include "game/terrain_marks.hpp"
#include <array>
#include <memory>

// 草エディターの下画面。何を出すかは View で渡し、見た目と動きだけを持つ。全部ゲームのスレッドで触る。
namespace gohan::game::grass {
// 触れる所。Map より前は、レイアウトの Buttons と同じ並び。
enum class Part : std::uint8_t { Undo, Grow, Erase, Smaller, Larger, Decide, Close, Marks, ZoomOut, ZoomIn, Map, Less, More, Rail, AskNo, AskYes, None };
inline constexpr unsigned ButtonCount = unsigned(Part::Map);
inline constexpr int OpacityStep = 5;
Part HitTest(int x, int y, bool ask);
int OpacityAt(float x);     // 棒の上の、画面の x が指す不透明度
float KnobAt(int opacity);  // つまみの中心（棒の中心から左が正）

struct View {
    std::shared_ptr<const std::array<std::uint8_t, Bytes>> cells; // 草の表。revision が変わったら写し直す
    unsigned revision = 0;
    int pixels = 4, left = 0, top = 0; // 1 マスの画素と、村の左上から地図の左上まで（画素）
    std::array<terrain::Mark, terrain::MaxMarks> marks{};
    unsigned mark_count = 0;
    bool show_marks = true;
    float me_x = 0, me_y = 0; // 自分の場所（マス）
    bool brush = false;       // ブラシの枠を出すか
    Cell at;                  // 枠の真ん中のマス
    int size = 3, opacity = 100;
    bool erase = false;
    bool decide = false;      // 「けってい」を押せるか
    bool ask = false;         // 閉じてよいかの確認の窓
    Part pressed = Part::None;
};

class Board final : public PanelContent {
  public:
    void Prepare(std::shared_ptr<const Assets> assets) { assets_ = std::move(assets); failure_ = ""; }
    void Set(const View &view) { view_ = view; }
    void Decided(Part part); // 確認の窓のボタンの、決めた動き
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
    void Text(const char *name, const char *text);
    void Clip(generated::NwLytPicture *, float x, float y, float w, float h, float u, float v, float du, float dv); // 地図の中の画素。はみ出す所を切る
    void Press(Part part, bool on);
    void Common(Part part, unsigned look, bool on);
    void Upload();     // 草の表
    void DrawBrush();  // ブラシの枠の絵
    void ApplyMap();
    void ApplyTools();
    void Animate();
    std::shared_ptr<const Assets> assets_;
    enum AskId : unsigned { No, Yes, Asks };
    lyt::Arc arc_, button_arc_, scroll_arc_;
    lyt::ScrollBar scroll_;
    lyt::CommonButton asks_[Asks];
    lyt::ArcLayout main_, ask_;
    View view_, applied_;
    std::uint8_t *Pixels(std::uint32_t offset) { return static_cast<std::uint8_t *>(arc_.Reader()->arc_data) + offset; } // 資源の写しの中の絵
    generated::NwLytPicture *mark_panes_[terrain::MaxMarks]{}; // 毎フレーム動く物は、名前で探し直さない
    generated::NwLytPane *line_panes_[2][8]{};
    float rest_[ButtonCount]{}; // 押していない時の、ボタンの組の高さ
    bool applied_valid_ = false, built_ = false, shown_ = false;
    unsigned frame_ = 0, time_ = 0;
    const char *failure_ = "";
};
} // namespace gohan::game::grass
