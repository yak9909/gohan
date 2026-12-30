#pragma once
#include "features/map_editor/rules.hpp"
#include "game/game_sound.hpp"
#include <memory>
#include <span>
#include <vector>

// マップエディターのタッチと A（真ん中の実行範囲）の流れ（PC でも試す）。ゲームには World を通して触る。
// 毎フレーム 1 点: Step（地図の指 → 範囲選択の毎フレーム）→ Center（A）。画面のボタンの上で始まった指は、呼ぶ側が渡さない。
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
    struct Carried { std::int16_t x, y; std::uint32_t value; };
    struct Input {
        rules::Mode mode = rules::Mode::Place;
        rules::View view;
        bool down = false;
        int px = 0, py = 0;
        bool busy = false; // 画面の出入りの途中・ボタンの上で始まった指（押していない扱い）
    };
    void Reset();
    // 1 フレームの点。
    void Step(const Input &, World &);
    // A（真ん中の実行範囲）。side はメニューの一辺（RangeSide の前）。
    void Center(rules::Mode, const rules::View &, int side, bool pressed, bool held, World &);
    // 範囲選択を離れた: 音を出さずに一覧を閉じ、運ぶのをやめ、選択を解く。
    void LeaveSelect(World &);
    // 一覧で決まった行（game::MapBoard::ListRow の番号）。
    void RunListAction(int row, const rules::View &, World &);
    // 運ぶのをやめる（音なし）。
    void CancelCarry();

    // 上画面と下画面に見せる今の状態。
    bool CenterShown() const { return carry_ == Carry::None && !list_busy_ && !down_; }
    bool Finger(rules::Cell &c) const { c = finger_; return finger_valid_; }
    bool Down() const { return down_; } // 地図の指を受けている
    bool Dragging() const { return kind_ == Kind::SelDrag; }
    bool ShownSelection(rules::Rect &) const;
    // 選択のマスの印（無ければ四角の中が全部）。
    const rules::SelectionMask *Mask() const { return masked_ ? mask_.get() : nullptr; }
    bool Selected(int x, int y) const { return selected_ && selection_.Has(x, y) && (!masked_ || mask_->Has(x, y)); }
    // 範囲の枠（格子線の番号の 2 点）。markers は引いている途中の始点・終点の印。出さなければ false。
    // 運んでいる間は行き先のずれだけ動く。
    bool Frame(const rules::View &, rules::Cell &a, rules::Cell &b, bool &markers) const;
    // 運んでいる物と行き先のずれ。指で運ぶ間は見える所の動き、待っている間は真ん中のマスの動きを足す。
    Carry Carrying() const { return carry_; }
    std::span<const Carried> CarriedItems() const { return carried_; }
    void CarryOffset(const rules::View &v, int &ox, int &oy) const {
        const auto now = CarryBase(v);
        ox = held_.x + snap_x_ + now.x - carry_from_.x; oy = held_.y + snap_y_ + now.y - carry_from_.y;
    }
    bool Moving() const { return carry_ == Carry::Move || carry_ == Carry::MoveArmed; }
    // スポイトの長押しの進み（0〜1。出さなければ負）と、押した画素。
    float Progress(int &px, int &py) const { px = pick_x_; py = pick_y_; return progress_; }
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
    bool Armed() const { return carry_ == Carry::CopyArmed || carry_ == Carry::MoveArmed; }
    rules::Cell CarryBase(const rules::View &v) const { return Armed() ? v.at : rules::Cell{v.left, v.top}; }
    void StartCarry(Carry, const rules::View &, int px, int py, World &);
    bool Lift(Carry, const rules::View &, int px, int py, World &);
    void MoveCarry(const rules::View &, int px, int py);
    bool Placeable(int ox, int oy, World &) const;
    float CarryWorldX(int ox) const;
    void Commit(const rules::View &, World &);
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
    rules::Cell carry_from_{}, held_{}; // 動きを数え始めた所と、待っている間に動いた分
    int press_x_ = 0, press_y_ = 0;
    int snap_x_ = 0, snap_y_ = 0, sound_x_ = 0, sound_y_ = 0;
};
} // namespace gohan::features::map_editor
