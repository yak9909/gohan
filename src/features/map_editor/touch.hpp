#pragma once
#include "features/map_editor/rules.hpp"
#include "game/game_sound.hpp"
#include <memory>
#include <span>
#include <vector>

// マップエディターのタッチと A（真ん中の実行範囲）の流れ（PC でも試す）。ゲームには World を通して触る。
// 毎フレーム 1 点: Step（モード一覧の指の振り分け → 盤面の指 → 範囲選択の毎フレーム）→ Center（A）。
namespace gohan::features::map_editor {
namespace sound = game::sound;

class World {
  public:
    virtual ~World() = default;
    // マスの値（村の外は false）。
    virtual bool Item(int x, int y, std::uint32_t &value) = 0;
    virtual void BeginStroke() = 0; // 1 回のタッチ・1 回の A の始め（「配置するアイテムが無い」の知らせを 1 回に）
    virtual void Place(int x, int y) = 0;
    virtual void Erase(int x, int y) = 0;
    // 値（旗ごと）をそのまま書く（空きのマスへ。持ち上げた物を置く時）。
    virtual void Put(int x, int y, std::uint32_t value) = 0;
    virtual void Pick(int x, int y) = 0;
    // 名前: 指に付いて動く／コマを基準。そのマスに物が無ければ隠す。
    virtual void ShowNameAtPoint(int x, int y, int px, int py) = 0;
    virtual void ShowName(int x, int y) = 0;
    virtual void HideName() = 0;
    virtual void Sound(std::uint32_t id) = 0;
    virtual void PitchedSound(std::uint32_t id, float world_x) = 0;
    // 範囲の一覧（基準はマス (x, y)）。
    virtual void OpenList(int x, int y) = 0;
    virtual bool ListBusy() = 0;
    virtual void CloseList() = 0;
};

class Touch {
  public:
    enum class Kind : std::uint8_t { None, Ignore, Paint, Erase, Hold, Pick, SelPendIn, SelPendOut, SelDrag, CarryDrag };
    // 運ぶ状態。*Armed は一覧で「複製」「移動」を選び、次のタッチか A を待っている。
    enum class Carry : std::uint8_t { None, Move, Copy, CopyArmed, MoveArmed };
    enum class Look : std::uint8_t { Plain, Selected, Dropped };
    struct Carried { std::int16_t x, y; std::uint32_t value; };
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
    // 範囲選択を離れた: 音を出さずに一覧を閉じ、運ぶのをやめ、選択を解く。
    void LeaveSelect(World &);
    // 一覧で決まった行（game::MapBoard::ListRow の番号）。
    void RunListAction(int row, int vx, int vy, World &);
    // 運ぶのをやめる（音なし）。
    void CancelCarry();

    // 上画面と盤面に見せる今の状態。
    bool CenterShown() const { return carry_ == Carry::None && !list_busy_ && !down_; }
    bool Finger(rules::Cell &c) const { c = finger_; return finger_valid_; }
    bool Dragging() const { return kind_ == Kind::SelDrag; }
    bool ShownSelection(rules::Rect &) const;
    // 選択のマスの印（無ければ四角の中が全部）。
    const rules::SelectionMask *Mask() const { return masked_ ? mask_.get() : nullptr; }
    bool Selected(int x, int y) const { return selected_ && selection_.Has(x, y) && (!masked_ || mask_->Has(x, y)); }
    // 盤面のアイテムのコマの見た目（範囲の中 = 選択、置いた直後の 4 フレームは置いた直後）。
    Look ItemLook(int x, int y) const;
    // 範囲の枠（格子線の番号の 2 点）。markers は引いている途中の始点・終点の印。出さなければ false。
    // 運んでいる間は行き先のずれ（盤面 vx, vy の時）だけ動く。
    bool Frame(int vx, int vy, rules::Cell &a, rules::Cell &b, bool &markers) const;
    // 運んでいる物と行き先のずれ（盤面 vx, vy の時）。
    Carry Carrying() const { return carry_; }
    std::span<const Carried> CarriedItems() const { return carried_; }
    void CarryOffset(int vx, int vy, int &ox, int &oy) const { ox = snap_x_ + (vx - carry_vx_); oy = snap_y_ + (vy - carry_vy_); }
    bool Moving() const { return carry_ == Carry::Move || carry_ == Carry::MoveArmed; }
    unsigned CarryFrames() const { return carry_frames_; }
    unsigned DropFrames() const { return drop_frames_; }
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
    void SelectRelease(const Input &, World &);
    void SelectFrame(const Input &, World &);
    void CancelSelection(World &);
    void ClearSelection() { selected_ = false; masked_ = false; }
    unsigned Capture(World &);
    void StartCarry(Carry, int vx, int vy, int px, int py, World &);
    bool Lift(Carry, int vx, int vy, int px, int py, World &);
    void MoveCarry(int px, int py);
    bool Placeable(int ox, int oy, World &) const;
    float CarryWorldX(int ox) const;
    void Commit(int vx, int vy, World &);
    bool down_ = false, finger_valid_ = false;
    rules::Cell finger_{}, last_{-1, -1}, hold_{};
    int start_x_ = 0, start_y_ = 0, last_px_ = 0, last_py_ = 0;
    unsigned hold_frames_ = 0;
    float progress_ = -1.0f;
    int pick_x_ = 0, pick_y_ = 0;
    Kind kind_ = Kind::None;
    bool wait_up_ = false;   // 一覧が指を使っていた: 離すまで点を使わない
    bool list_busy_ = false; // 一覧が出ている（このフレームに見た値）
    // 範囲選択
    bool selected_ = false, masked_ = false;
    rules::Rect selection_{};
    std::unique_ptr<rules::SelectionMask> mask_;
    rules::Cell sel_start_{}, grid0_{}, grid1_{}, step_{};
    bool a_selecting_ = false;
    rules::Rect anchor_{};
    // 運ぶ
    Carry carry_ = Carry::None;
    std::vector<Carried> carried_;
    int carry_vx_ = 0, carry_vy_ = 0, press_x_ = 0, press_y_ = 0;
    float base_x_ = 0, base_y_ = 0, pix_x_ = 0, pix_y_ = 0;
    int snap_x_ = 0, snap_y_ = 0, sound_x_ = 0, sound_y_ = 0;
    unsigned carry_frames_ = 0, drop_frames_ = ~0u;
    // モード一覧の指（エディターの指が無い時に一覧の上で始まった指は、離すまで一覧だけが受ける）
    bool list_stroke_ = false, list_held_ = false, list_shown_down_ = false, list_up_next_ = false;
    int list_x_ = 0, list_y_ = 0;
};
} // namespace gohan::features::map_editor
