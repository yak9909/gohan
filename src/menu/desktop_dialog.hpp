#pragma once
#include "menu/desktop_state.hpp"
#include "menu/engine.hpp"
#include "menu/surface.hpp"

// デスクトップの入力の窓（数値・選ぶ・複数選択・確認）。エンジンの要求（Ui・Dialog）に答える約束は一覧の入力の枠と同じで、
// 見た目と操作だけをデスクトップ用にした（docs/design/desktop.md 第 3.4 節）。ボタンの割り当て（Key）は扱わない。
// 数値はスライダー・数字のボタンで入れ、入力欄をクリックすると下画面に数字のキーを出してタッチで打てる。
namespace gohan::menu::desktop {
class InputDialog {
  public:
    static constexpr unsigned kMaxKeys = 24, kMaxRows = 8;
    // 毎フレーム。要求が出たら始め、無くなったら終える。
    void Sync(const Engine &engine);
    bool Active() const { return kind_ != Kind::None; }
    bool BottomKeypad() const { return Active() && bottom_; }
    const Rect &Bounds() const { return rect_; }
    // 上画面のクリック（左クリックで押して離した所）。窓の外は何もしない。
    void Click(Engine &engine, int x, int y, u32 now);
    // 押した所がスライダーなら、つかんで値を合わせる（true）。以後 Drag で動かし、Release で放す。
    bool Press(int x, int y);
    void Drag(int x);
    void Release() { dragging_ = false; }
    // ボタン（押した瞬間）: A 決定・B 取消・十字（数値は左右で増減、行は上下で動く）・X は複数選択の決定。
    void Keys(Engine &engine, u16 pressed, u32 now);
    // 下画面の数字のキー（下画面の画素）。触れた所のキーを、同じキーの上で離した時に打つ。
    void Touch(Engine &engine, bool touching, int x, int y, u32 now);
    void Paint(Surface &surface, int cursor_x, int cursor_y) const;
    void PaintBottom(Surface &surface) const;

  private:
    enum class Kind : u8 { None, Number, List, Check, Confirm };
    struct Key {
        char code = 0;      // '0'〜'9'・'A'〜'F'・'.'・'-'・'b'（1 字消す）・'x'（全部消す）・'o'（決定）・'c'（取消）
        char label[24]{};
        Rect top{}, bottom{}; // 上画面の窓の中・下画面
        bool enabled = true;
    };
    void Begin(const Engine &engine);
    void Layout();
    void AddKey(char code, const char *label, Rect top, Rect bottom, bool enabled = true);
    void Type(Engine &engine, char code, u32 now);
    void Finish(Engine &engine, u32 now);
    void Cancel(Engine &engine);
    void SetValue(s32 value);
    s32 Parse() const;
    void ShowValue();
    int RowAt(int x, int y) const;
    Rect SliderTrack() const;
    Format ValueFormat() const;

    Kind kind_ = Kind::None;
    UiKind ui_ = UiKind::None;
    DialogKind dialog_ = DialogKind::None;
    u16 item_ = kNoItem;
    const ItemDef *def_ = nullptr;
    char title_[96]{};
    char message_[core::limits::MenuText]{};
    const char *yes_ = "OK";
    Rect rect_{};
    Rect field_{};
    // 数値
    s32 value_ = 0, min_ = 0, max_ = 0, step_ = 1;
    char text_[16]{};
    bool fresh_ = true;    // 次の数字で入力欄を置き換える（開いた時・スライダーの後）
    bool dragging_ = false;
    bool bottom_ = false;  // 下画面の数字のキーを出している
    Key keys_[kMaxKeys]{};
    unsigned key_count_ = 0;
    int touch_key_ = -1;   // 下画面で触れているキー
    bool touching_ = false;
    // 選ぶ・複数選択
    int count_ = 0, index_ = 0, top_ = 0;
    u32 mask_ = 0;
    bool immediate_ = false;
};
} // namespace gohan::menu::desktop
