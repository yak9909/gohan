#pragma once
#include "game/lyt/group_anim.hpp"
#include "game/panel_content.hpp"
#include "game/sd_file.hpp"
#include "game/style.hpp"

// スタイル変更の画面の見た目（SD の common/hhd_charcreate.arc）。下画面に地・顔か髪の部品、上画面に吹き出し。
// 出入りと片付けの順は BottomScreenPanel が決める。何を選んだか・触れた的は使う側が渡す。ゲームのスレッドから。
namespace gohan::game::style {
struct View {
    bool hair_mode = false; // 髪の画面（でなければ顔）
    bool girl = false;
    Choice choice;
    int page = 0;      // 髪の中央の枠のページ
    float offset = 0;  // その枠のずれ（画素）
    Target pressed;    // 触れている的
};
class Screen final : public PanelContent {
  public:
    enum class Failure { None, File, Memory, Layout };
    Screen();
    void Open(); // 新しく開く前に。失敗を忘れ、資源を読み始める
    void Set(const View &view) { view_ = view; }
    void Decide(Target target) { decided_ = target; } // 決めた動きを流す
    bool Shown() const { return phase_ != Phase::None; } // 組み終えて、出始めた
    bool Live() const { return phase_ == Phase::Live; } // 出終わって、触れてよい
    Failure Error() const { return failure_; }
    // BottomScreenPanel から。
    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override { return phase_ == Phase::Gone; }
    void Draw() override;
    void Detach() override;
    void Reset() override;

  private:
    enum Layer : unsigned { Back, Face, Eye, Hair, Top, Layers };
    enum class Phase { None, Entering, Live, Leaving, Gone };
    struct Part {
        lyt::ArcLayout layout;
        lyt::GroupAnim in, out, loop;
    };
    struct PanePose { generated::NwLytPane *pane = nullptr; tables::Track::Target target{}; float base = 0; };
    struct Pressing { // 沈めている的と、元の値
        Target target;
        const tables::Press *press = nullptr;
        Layer layer = Back;
        char prefix[8]{};
        bool deciding = false;
        float frame = 0;
        PanePose pose[4];
        std::uint8_t colour[40][2]{}; // ボタンの色の元の値。Text の行は文字と縁の 2 つ
    };
    bool BuildParts();
    bool FindPanes();
    generated::NwLytPane *Find(Layer layer, const char *format, int a, int b = 0);
    void Apply();
    void ApplyHairPages();
    void BeginPress(Target target);
    void EndPress(bool decided);
    void Pose(bool deciding, float frame);
    template <class F> void EachColour(F f);
    void StepPress();

    SdFile file_;
    lyt::Arc arc_;
    Part parts_[Layers];
    View view_, applied_;
    bool applied_valid_ = false;
    Phase phase_ = Phase::None;
    Failure failure_ = Failure::None;
    unsigned fade_ = 0;
    Target decided_;
    Pressing pressing_;
    struct Panes {
        generated::NwLytPane *eye_frame[tables::EyeShapes], *hair_frame[3][tables::HairCells], *hair_page[3], *hair_all;
        generated::NwLytPicture *eye[tables::EyeShapes], *iris[tables::EyeShapes], *eye_skin[tables::EyeShapes];
        generated::NwLytPicture *hair[3][tables::HairCells], *hair_skin[3][tables::HairCells];
        generated::NwLytPicture *eye_swatch[tables::EyeColors], *skin_swatch[tables::Skins], *hair_swatch[tables::HairColors];
        generated::NwLytPane *face_group, *hair_group, *mode_text, *boy_icon, *girl_icon, *back_all, *top_all;
    } panes_{};
};
} // namespace gohan::game::style
