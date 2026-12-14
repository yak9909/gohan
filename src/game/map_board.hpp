#pragma once
#include "game/label_content.hpp"
#include "game/lyt/arc_layout.hpp"
#include "game/map_mode_list.hpp"
#include "game/panel_content.hpp"
#include <cstdint>
#include <memory>
#include <span>
#include <string>

// マップエディターの下画面（模様替えの画面と同じ chip.arc の盤面とコマ）。
// 盤面は大きさのアニメの 8×8 を焼いてから 7×7 に書き換え、扉・窓・投函ボタンを隠す。コマはアイテム（C）と建物（P）。
// 組み立ては 1 フレームに 1 段。全部ゲームのスレッドで触る。
namespace gohan::game {
class MapBoard final : public PanelContent {
  public:
    static constexpr int View = 7;
    static constexpr unsigned MaxChips = 224;
    // コマの種類（色）。Building は最後。
    enum Kind : std::uint8_t { Item, Fgobj, Rock, Flower, Yellow, Buried, Design, Building, Kinds };
    // 普通／選択／持ち上げ（drag ＋ loop）／置いた直後（drop2 ＋ loop）。
    enum Look : std::uint8_t { Plain, Selected, Carried, Dropped };
    // ghost = 持ち上げたコマ（行き先のマスに描き、盤面のコマより手前）。
    struct Want { int x, y; std::uint8_t kind, look; bool ghost = false; };
    // 範囲の一覧の行（決まった行の番号）。
    enum ListRow : int { RowCopy, RowErase, RowFill, RowMove, RowCancel, ListRows };
    // 一覧へ渡すボタン（押している物）。
    struct ListKeys { bool a = false, b = false, up = false, down = false, left = false, right = false; };

    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override;
    void Draw() override;
    void Detach() override;
    void Reset() override;

    // 毎フレーム（Update の前）: 盤面の左上と、出すコマ。carry・drop は持ち上げ・置いてからのフレーム（アニメの拍）。
    void SetChips(std::span<const Want>, int vx, int vy, unsigned carry_frames = 0, unsigned drop_frames = ~0u);
    // 範囲の一覧（ゲームの持ち物の選択窓）。基準はマス (x, y) の中心。出ていれば開かない。
    bool OpenList(int x, int y);
    bool ListBusy() const;
    // 閉じ始める（出ていなければ何もしない）。
    void CloseList();
    // 毎フレーム（Update の前）: 一覧へ渡すボタン。一覧が出ていない間は使わない。
    void SetListKeys(const ListKeys &keys) { list_keys_ = keys; }
    // 決まった行（取消・窓の外のタッチは −1 のまま）。受け取ったら消える。
    int TakeListDecision() { const int d = list_decided_; list_decided_ = -1; return d; }
    // 盤面の中心（下画面の中心を原点、y は上が正）。組み終わる前は false。
    bool Origin(float &x, float &y) const;
    // 出入りのアニメの途中（タッチを受けない）。
    bool Moving() const;
    bool Live() const { return built_ && !abandoned_; }
    // 名前の吹き出し（持ち物欄の物）。語はアイテムの値（上位の旗ごと）から作る。
    // ShowName はそのマスのコマを基準に、ShowNameAtPoint は盤面の中心を基準に「指 − 中心」をずらす（指に付いて動く）。
    // そのマスにアイテムのコマが無ければ隠して false。盤面を動かした・そのマスのコマがほかへ回ったら Update で隠す。
    bool ShowName(int x, int y, std::uint32_t value);
    bool ShowNameAtPoint(int x, int y, std::uint32_t value, int px, int py);
    void HideName();
    bool NameShown(int &x, int &y) const;
    // モード一覧: 毎フレーム（Update の前）に今のモードと一覧の指を渡し、決まったモードを受け取る（無ければ −1）。
    void SetModeInput(unsigned mode, bool held, int x, int y) { mode_ = mode; mode_held_ = held; mode_x_ = x; mode_y_ = y; }
    int TakeModeDecision() { const int d = mode_decided_; mode_decided_ = -1; return d; }
    bool ModeListContains(int x, int y) const { return Live() && modes_.Contains(x, y); }
    // 範囲の枠（格子線の番号の 2 点、村のマス）。markers は引いている途中の始点・終点の印。毎フレーム（Update の前）。
    void SetFrame(bool shown, int ax, int ay, int bx, int by, bool markers) {
        frame_shown_ = shown; frame_a_[0] = ax; frame_a_[1] = ay; frame_b_[0] = bx; frame_b_[1] = by; frame_markers_ = markers;
    }
    // 下画面左上の箱の文字（中身が同じなら書き直さない）。
    void SetLabel(std::string text) { label_text_ = std::move(text); }
    // 組み立ての失敗の文言（無ければ空）。片付けた後も、次に開くまで残す。
    const char *Failure() const { return failure_; }
    void ClearFailure() { failure_ = ""; }

  private:
    struct Chip {
        lyt::ArcLayout layout;
        std::uint8_t kind = 0, look = Plain;
        bool used = false, ghost = false;
        int x = 0, y = 0;
        generated::NwLytPane *all = nullptr, *rotate = nullptr, *button = nullptr;
    };
    enum Anim : std::uint8_t { Touch, Select, Drag, Drop2, Loop, Anims };
    bool Fail(const char *why) { failure_ = why; return false; }
    bool BuildBoard();
    bool Expand();
    bool BuildChip(Chip &, std::uint8_t kind);
    void Assign();
    void Calc(Chip &, std::uint8_t look);
    Chip *ChipAt(int x, int y);
    bool ShowNameOn(int x, int y, std::uint32_t value, generated::NwLytPane *anchor, const float (&offset)[3]);
    generated::SsysMaLayoutNode *NameLayout();
    void NameCalc();
    // 名前の吹き出しの窓（ゲームの物。1,262 B 以上）と語（script::WordFix<33>）。
    alignas(8) std::uint8_t name_[1280]{};
    alignas(8) std::uint8_t word_[96]{};
    bool name_made_ = false, name_loaded_ = false, name_built_ = false;
    Chip *name_chip_ = nullptr;
    int name_x_ = -1, name_y_ = -1, name_vx_ = 0, name_vy_ = 0;
    // 範囲の一覧（ゲームの持ち物の選択窓。2,832 B 以上）と、基準のペインの代わり（+72/+76 = 大きさだけ読まれる）。
    void StepList();
    float MeasureText(generated::NwLytTextBox *, const std::uint16_t *text, unsigned length);
    generated::ItemSelectWindow *List() { return reinterpret_cast<generated::ItemSelectWindow *>(list_); }
    alignas(8) std::uint8_t list_[2880]{};
    alignas(8) std::uint8_t anchor_pane_[80]{};
    bool list_made_ = false, list_loaded_ = false, list_built_ = false;
    ListKeys list_keys_{};
    std::uint32_t list_prev_ = 0, list_hold_[32]{};
    int list_decided_ = -1;
    unsigned carry_frames_ = 0, drop_frames_ = ~0u;
    unsigned ghost_start_ = 0;
    lyt::ArcLayout group_; // cip_group_00（範囲の枠）
    generated::NwLytPane *group_win_ = nullptr, *group_start_ = nullptr, *group_end_ = nullptr;
    bool frame_shown_ = false, frame_markers_ = false, frame_drawn_ = false;
    int frame_a_[2]{}, frame_b_[2]{};
    MapModeList modes_;
    unsigned mode_ = 0;
    bool mode_held_ = false;
    int mode_x_ = 0, mode_y_ = 0, mode_decided_ = -1;
    LabelContent label_;
    std::string label_text_, label_shown_;
    bool label_set_ = false, label_ready_ = false;
    lyt::Arc arc_;
    lyt::ArcLayout board_;
    lyt::InOut motion_;
    generated::NwLytPane *room_ = nullptr;
    generated::UiAnim anims_[Anims]{};
    bool anims_made_ = false;
    std::unique_ptr<Chip[]> chips_;
    unsigned made_ = 0;
    Want wants_[MaxChips]{};
    unsigned want_count_ = 0;
    Chip *order_[MaxChips]{};
    unsigned order_count_ = 0;
    int vx_ = 0, vy_ = 0;
    unsigned frame_ = 0;
    int room_id_ = -1;
    const char *failure_ = "";
    bool built_ = false, shown_ = false, abandoned_ = false;
};
} // namespace gohan::game
