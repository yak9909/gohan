#pragma once
#include "features/map_editor/rules.hpp"

// マップエディターのタッチと A（真ん中の実行範囲）の流れ（PC でも試す）。ゲームには World を通して触る。
// 毎フレーム 1 点: Step（モード一覧の指の振り分け → 盤面の指）→ Center（A）。
namespace gohan::features::map_editor {
namespace sound {
inline constexpr std::uint32_t RangeStart = 0x01000452; // 範囲を引き始めた
inline constexpr std::uint32_t RangeStep = 0x010003A6;  // 引いている間、終点が格子線 1 本動いた（音程つき）
inline constexpr std::uint32_t SelectOn = 0x01000403;   // 選んだ
inline constexpr std::uint32_t SelectOff = 0x01000404;  // 選択を解いた
} // namespace sound

class World {
  public:
    virtual ~World() = default;
    // マスの値（村の外は false）。
    virtual bool Item(int x, int y, std::uint32_t &value) = 0;
    virtual void BeginStroke() = 0; // 1 回のタッチ・1 回の A の始め（「配置するアイテムが無い」の知らせを 1 回に）
    virtual void Place(int x, int y) = 0;
    virtual void Erase(int x, int y) = 0;
    virtual void Pick(int x, int y) = 0;
    // 名前: 指に付いて動く／コマを基準。そのマスに物が無ければ隠す。
    virtual void ShowNameAtPoint(int x, int y, int px, int py) = 0;
    virtual void ShowName(int x, int y) = 0;
    virtual void HideName() = 0;
    virtual void Sound(std::uint32_t id) = 0;
    virtual void PitchedSound(std::uint32_t id, float world_x) = 0;
};

class Touch {
  public:
    enum class Kind : std::uint8_t { None, Ignore, Paint, Erase, Hold, Pick, SelPendIn, SelPendOut, SelDrag };
    struct Input {
        rules::Mode mode = rules::Mode::Place;
        rules::Origin origin;
        int vx = 0, vy = 0;
        bool down = false;
        int px = 0, py = 0;
        bool busy = false; // 盤面の出入りのアニメの途中（押していない扱い）
        bool list = false; // この点がモード一覧の矩形の中
    };
    void Reset();
    // 1 フレームの点。
    void Step(const Input &, World &);
    // A（真ん中の実行範囲）。side はメニューの一辺（RangeSide の前）。
    void Center(rules::Mode, int vx, int vy, int side, bool pressed, bool held, World &);
    // モードを範囲選択から離した（音なしで選択を解く）。
    void LeaveSelect() { selected_ = false; }

    // 上画面と盤面に見せる今の状態。
    bool CenterShown() const { return !down_; }
    bool Finger(rules::Cell &c) const { c = finger_; return finger_valid_; }
    bool Dragging() const { return kind_ == Kind::SelDrag; }
    bool ShownSelection(rules::Rect &) const;
    bool Selected(int x, int y) const { return selected_ && selection_.Has(x, y); }
    // 範囲の枠（格子線の番号の 2 点）。markers は引いている途中の始点・終点の印。出さなければ false。
    bool Frame(rules::Cell &a, rules::Cell &b, bool &markers) const;
    // スポイトの長押しの進み（0〜1。出さなければ負）と、押した画素。
    float Progress(int &px, int &py) const { px = pick_x_; py = pick_y_; return progress_; }
    // モード一覧へ渡す指。
    bool ListHeld(int &x, int &y) const { x = list_x_; y = list_y_; return list_held_; }
    Kind State() const { return kind_; }

  private:
    void Sample(const Input &, World &);
    void Release();
    void TraceTo(const Input &, World &);
    void Visit(const Input &, int cx, int cy, World &);
    void SelectPress(const Input &, bool inside, rules::Cell t, World &);
    void SelectMove(const Input &, World &);
    void SelectRelease(World &);
    void CancelSelection(World &);
    bool down_ = false, finger_valid_ = false;
    rules::Cell finger_{}, last_{-1, -1}, hold_{};
    int start_x_ = 0, start_y_ = 0, last_px_ = 0, last_py_ = 0;
    unsigned hold_frames_ = 0;
    float progress_ = -1.0f;
    int pick_x_ = 0, pick_y_ = 0;
    Kind kind_ = Kind::None;
    // 範囲選択
    bool selected_ = false;
    rules::Rect selection_{};
    rules::Cell sel_start_{}, grid0_{}, grid1_{}, step_{};
    bool a_selecting_ = false;
    rules::Rect anchor_{};
    // モード一覧の指（エディターの指が無い時に一覧の上で始まった指は、離すまで一覧だけが受ける）
    bool list_stroke_ = false, list_held_ = false, list_shown_down_ = false, list_up_next_ = false;
    int list_x_ = 0, list_y_ = 0;
};
} // namespace gohan::features::map_editor
