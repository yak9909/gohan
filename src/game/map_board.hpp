#pragma once
#include "game/choice_window.hpp"
#include "game/heap.hpp"
#include "game/lyt/arc_layout.hpp"
#include "game/map_assets.hpp"
#include "game/map_icons.hpp"
#include "game/panel_content.hpp"
#include "game/terrain_marks.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

// マップエディターの下画面。何を出すかは View と SetCells で渡し、見た目と動きだけを持つ。全部ゲームのスレッドで触る。
// 地図は 1 枚の絵にまとめて描き、変わった時だけ作り直す。名前の吹き出し・範囲の一覧・範囲の枠はゲームの物。
namespace gohan::game::map {
// 触れる所。Map より前は、レイアウトの Buttons と同じ並び。始めの 4 つはモードの番号と同じ。
enum class Part : std::uint8_t { Place, Erase, Select, Pick, Close, Marks, ZoomOut, ZoomIn, Smaller, Larger, Item, Map, Slot, None };
inline constexpr unsigned ButtonCount = unsigned(Part::Map);
struct Hit {
    Part part = Part::None;
    int slot = -1; // Part::Slot の時の、持ち物の穴の番号
    bool operator==(const Hit &) const = default;
};
Hit HitTest(int x, int y, bool bag); // bag: 持ち物を開いている
inline constexpr std::uint32_t NoItem = 0x7FFE;
inline constexpr unsigned Recent = 8, Pocket = 16, Slots = Recent + Pocket; // 持ち物の穴: 最近使った物、実際の持ち物

struct Want { // 見える所の 1 マス
    std::uint32_t value = NoItem;
    std::uint8_t kind = 0;                 // Kind
    bool house = false, chosen = false;    // 建物がある・選んでいる（運んでいる）
    bool operator==(const Want &) const = default;
};
struct View {
    int tile = 24, left = 0, top = 0;      // 1 マスの画素と、見える所の左上のマス
    int at_x = 0, at_y = 0, side = 1;      // 広さの枠の真ん中と一辺
    bool range = false;                    // 広さの枠を出すか
    std::array<terrain::Mark, terrain::MaxMarks> marks{};
    unsigned mark_count = 0;
    bool show_marks = true;
    unsigned mode = 0;
    int size = 1;                          // 「広さ」の数字
    bool larger = true, smaller = true;    // 拡大・縮小できるか
    Hit pressed;
    std::uint32_t item = NoItem;           // 置くアイテム（未設定なら NoItem）
    std::string name;                      // その名前
    bool bag = false;                      // 持ち物を開いているか
    std::array<std::uint32_t, Slots> slots{};
    int chosen = -1;                       // 輪を付ける穴
};

class Board final : public PanelContent {
  public:
    static constexpr unsigned IconPlaces = Slots + 1; // 持ち物の穴と、置くアイテム
    // 範囲の一覧の行（決まった行の番号）。
    enum ListRow : int { RowCopy, RowErase, RowFill, RowMove, RowCancel, ListRows };
    using ListKeys = ChoiceWindow::Keys;

    static bool Wire() { return Icons::Wire(); }
    // 素材は、ゲームが途中で下画面を出し直しても組み直せるように、Retire を呼ぶまで持つ。
    void Prepare(std::shared_ptr<const Assets> assets) { assets_ = std::move(assets); failure_ = ""; retired_ = false; }
    void Retire() { retired_ = true; if (!built_ && !name_made_) assets_.reset(); } // 閉じた。片付いたら素材も返す
    void Set(const View &view) { view_ = view; }
    void Look(int tile, int left, int top) { view_.tile = tile; view_.left = left; view_.top = top; } // 名前や一覧を頼む前に、今の見える所を渡す
    void SetCells(std::span<const Want> cells); // 見える所のマス。左上から横の順。変わった時だけ描き直す
    bool Live() const { return built_ && shown_ && !abandoned_ && frame_ >= Slide; }
    bool BagMoving() const { return bag_frame_ != (view_.bag ? BagSlide : 0); }
    const char *Failure() const { return failure_; }
    // 範囲の一覧（ゲームの持ち物の選択窓）。基準はマス (x, y)。出ていれば開かない。
    bool OpenList(int x, int y);
    bool ListBusy() const { return list_.Busy(); }
    void CloseList() { list_.Close(); }
    void SetListKeys(const ListKeys &keys) { list_keys_ = keys; }
    int TakeListDecision() { return list_.TakeDecision(); } // 取消・窓の外のタッチは −1 のまま
    // 名前の吹き出し（持ち物欄の物）。語はアイテムの値（上位の旗ごと）から作る。見える所が動いたら隠す。
    void ShowName(int x, int y, std::uint32_t value);                       // マスを基準に
    void ShowNameAtPoint(int x, int y, std::uint32_t value, int px, int py); // 指に付いて動く
    void HideName();
    bool NameShown(int &x, int &y) const { x = name_x_; y = name_y_; return name_on_; }
    // 範囲の枠（格子線の番号の 2 点、村のマス）。markers は引いている途中の始点・終点の印。
    void SetFrame(bool shown, int ax, int ay, int bx, int by, bool markers) {
        frame_shown_ = shown; frame_a_[0] = ax; frame_a_[1] = ay; frame_b_[0] = bx; frame_b_[1] = by; frame_markers_ = markers;
    }

    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override;
    void Draw() override;
    void Detach() override;
    void Reset() override;

  private:
    static constexpr unsigned Slide = 12, BagSlide = 10; // 出入りのフレーム
    PanelBuild Fail(const char *why) { failure_ = why; return PanelBuild::Failed; }
    generated::NwLytPane *Find(const char *format, int index = 0);
    generated::NwLytPicture *Picture(const char *format, int index = 0) { return reinterpret_cast<generated::NwLytPicture *>(Find(format, index)); }
    static constexpr unsigned PictureBytes = Side * Side * 2, PixelBytes = 2 * PictureBytes + IconPlaces * IconBytes; // 地図 2 枚と、アイテムの絵の並び
    std::uint8_t *Pixels(unsigned offset) { return static_cast<std::uint8_t *>(pixels_.Get()) + offset; }
    void Press(Part part, bool on, bool off);
    void DrawMap();
    void ApplyMarks();
    void ApplyRange();
    void ApplyTools();
    void ApplyItem();
    bool PutIcon(unsigned place, const char *pane, int index, std::uint32_t item);
    void ApplyFrame();
    void Animate();
    void Name(int x, int y, std::uint32_t value, float at_x, float at_y, float height);
    void StepName();
    generated::SsysMaLayoutNode *NameLayout();
    std::shared_ptr<const Assets> assets_;
    Icons icons_;
    heap::TailBlock pixels_; // 書き換えながら直接貼る絵。GPU から読める所に置く
    lyt::Arc arc_;
    lyt::ArcLayout main_, group_; // group_: 範囲の枠（cip_group_00）
    generated::NwLytPane *group_win_ = nullptr, *group_start_ = nullptr, *group_end_ = nullptr;
    bool frame_shown_ = false, frame_markers_ = false, frame_drawn_ = false;
    int frame_a_[2]{}, frame_b_[2]{};
    View view_, applied_;
    std::vector<Want> cells_;
    std::vector<std::uint16_t> canvas_;
    unsigned icons_seen_ = 0;
    bool named_seen_ = false;
    int buffer_ = 0;      // 次に描く方の絵。GPU が読んでいる方は書き換えない
    bool redraw_ = true;
    std::array<std::uint32_t, IconPlaces> placed_{}; // 今貼ってあるアイテム
    generated::NwLytPicture *mark_panes_[terrain::MaxMarks]{};
    float rest_[ButtonCount]{}; // 押していない時の、ボタンの組の高さ
    // 名前の吹き出しの窓（ゲームの物。1,262 B 以上）と語（script::WordFix<33>）、基準のペインの代わり（位置と高さだけ読まれる）。
    alignas(8) std::uint8_t name_[1280]{};
    alignas(8) std::uint8_t word_[96]{};
    alignas(8) generated::NwLytPane name_anchor_{};
    bool name_made_ = false, name_loaded_ = false, name_built_ = false, name_on_ = false, name_fresh_ = false; // name_fresh_: このフレームに頼まれた
    int name_x_ = -1, name_y_ = -1;
    ChoiceWindow list_;
    ListKeys list_keys_{};
    bool applied_valid_ = false, built_ = false, shown_ = false, abandoned_ = false, retired_ = false;
    unsigned frame_ = 0, time_ = 0, bag_frame_ = 0;
    int room_ = -1;
    const char *failure_ = "";
};
} // namespace gohan::game::map
