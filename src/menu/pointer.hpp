#pragma once
#include "menu/desktop_state.hpp"

// 下画面のドラッグで動くカーソルと、R（左ボタン）・L（右ボタン）・タップ・ダブルタップ長押し
// （docs/design/desktop.md 第 3.2 節）。
// 生の座標と時刻を受ける純粋な状態機械。窓の移動・大きさ変更はここで Desktop に反映し、
// クリック・右クリック・閉じるは出来事として返す（項目の決定は呼び出し側）。
namespace gohan::menu::desktop {
// 下画面の移動量 → 上画面の倍率。指の速さで変える（小さい動きは小さく、大きい動きは大きく）。
// 形は libinput のタッチパッドの加速（減速・等倍・曲線で加速の 3 段）。しきい値は 3DS の下画面
// （幅約 61mm、約 5.2 画素/mm）の小ささに合わせて縮めた。
inline constexpr float kCursorGain = 2.5f;        // 等倍の区間の倍率（上画面の画素 / 下画面の画素）
inline constexpr float kPixelsPerMm = 5.2f;
inline constexpr float kSlowMmPerSecond = 5.0f;   // これより遅いと減速（0 で kSlowestFactor）
inline constexpr float kSlowestFactor = 0.3f;
inline constexpr float kFastMmPerSecond = 40.0f;  // これより速いと加速
inline constexpr float kFastestFactor = 2.0f;     // しきい値の 4 倍の速さで最大
// 指の揺れを捨てる幅（下画面の画素）。この幅の中の動きは無視し、越えた分だけ動かす（libinput のヒステリシス）。
inline constexpr float kJitterPixels = 1.5f;
float AccelerationFactor(float mm_per_second);
inline constexpr u32 kTapMilliseconds = 200;
// タップの後、この間に置いた指は「押したまま」（R を押している間と同じ）。離すと R を離したのと同じ。
inline constexpr u32 kDoubleTapMilliseconds = 300;
inline constexpr int kTapSlop = 4;             // タップと見なす動きの上限（画素、縦横の和）
inline constexpr int kScreenWidth = 400, kScreenHeight = 240;

struct PointerInput {
    u32 now = 0;
    bool touching = false;
    int touch_x = 0, touch_y = 0; // 下画面の座標
    bool r = false, l = false;    // 押している間 true
    float slide_x = 0, slide_y = 0; // スライドパッド（-1〜1、上が正）
};
// スライドパッドでカーソルを動かす速さ。遊びより小さい傾きは無視し、傾きの 2 乗で速くする。
inline constexpr float kSlideDeadZone = 0.15f;
inline constexpr float kSlidePixelsPerSecond = 700.0f; // 倒しきった時（上画面の画素/秒。利用者の指示で 280 の 2.5 倍）

enum class EventKind : std::uint8_t { None, Click, RightClick, Close };
struct PointerEvent {
    EventKind kind = EventKind::None;
    Hit hit{};      // Click は離した所、RightClick は押した所
    int x = 0, y = 0;
};

class Pointer {
  public:
    static constexpr unsigned kMaxEvents = 2;
    void Reset(int x, int y); // 開いた時。押下・接触・つかみを消す
    void Warp(int x, int y);  // 位置だけを置く（押下・つかみは残す。試験と、将来の位置合わせ用）
    // 1 フレーム。返り値は out に書いた出来事の数。
    unsigned Step(const PointerInput &input, Desktop &desktop, PointerEvent *out);
    int X() const { return static_cast<int>(x_); }
    int Y() const { return static_cast<int>(y_); }
    bool Grabbing() const { return grab_.id != 0; }
    // (x, y) にある物（項目・戻るボタン・タスクバーのボタンなど）を呼び出し側が答える。同じ物は同じ値、
    // 物の無い所は 0。クリックは押した物と離した物が同じ時だけ。窓の中身の 0 は題と同じくつかんで動かす。
    using TargetResolver = u32 (*)(void *context, const Hit &hit, int x, int y);
    void SetTargetResolver(TargetResolver resolve, void *context) { target_of_ = resolve; target_context_ = context; }
    // 右クリックのメニューが開いている間: 押しても窓をつかまず・前に出さず、離した所のクリック（当たりは空）だけを出す。
    void SetOverlay(bool on) { overlay_ = on; }
    // 直前の Step で起きた事（音を鳴らすため）。down・up はボタン（R・L・タップ・ダブルタップ長押し）の押す・離す、
    // tap はタップ（押すと離すが同じフレーム）、touch は下画面に指を置いた。
    struct Edges { bool down = false, up = false, tap = false, touch = false; };
    Edges LastEdges() const { return edges_; }
    // カーソルを動かす速さ（下画面の指の mm/s。スライドパッドの時は同じ動きになる指の速さに直す）。止まっていれば 0。
    float Speed() const { return (touching_ ? velocity_ : 0.0f) + slide_speed_; }
    // 描画用: カーソルの下の当たり。つかんでいる間はつかんだ端。
    Hit Hover(const Desktop &desktop) const;

  private:
    struct Grab {
        u16 id = 0;
        Part part = Part::Background;
        std::uint8_t edges = EdgeNone;
        Rect start{};
        int cursor_x = 0, cursor_y = 0;
    };
    float x_ = 200, y_ = 120;
    bool touching_ = false;
    int last_x_ = 0, last_y_ = 0, moved_ = 0;
    float center_x_ = 0, center_y_ = 0; // 揺れを捨てた指の位置（下画面）
    float velocity_ = 0;                // 前のフレームの指の速さ（mm/s）
    u32 last_now_ = 0;
    float slide_speed_ = 0;             // スライドパッドの速さ（指の mm/s に直した値）
    u32 slide_now_ = 0;
    bool sliding_ = false;
    u32 touch_start_ = 0;
    u32 last_tap_ = 0;
    bool tapped_ = false;     // 直前の接触がタップだった（last_tap_ が有効）
    bool touch_held_ = false; // ダブルタップの 2 回目の接触で押している
    bool r_prev_ = false, l_prev_ = false;
    bool pressed_ = false; // 押下中（つかみ以外）
    Hit press_{};
    Grab grab_{};
    bool overlay_ = false;
    Edges edges_{};
    TargetResolver target_of_ = nullptr;
    void *target_context_ = nullptr;
    u32 press_target_ = 0;
    u32 Resolve(const Hit &hit) const;
    void Press(Desktop &desktop);
    unsigned Release(Desktop &desktop, PointerEvent *out);
};
} // namespace gohan::menu::desktop
