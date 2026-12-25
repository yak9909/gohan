#pragma once
#include "menu/engine.hpp"
#include "menu/surface.hpp"

// 下画面（320×240）の数字のキーボード。一覧の数値の入力の枠と一緒に出る。
// 操作は旧版と同じ: 十字でキーを選んで A で押す、タッチは触れた瞬間に打つ、B で取り消す。
// 打った字は今の値の後ろに付く。範囲の外の値は、決定の時に範囲へ収める。
namespace gohan::menu {
class NumberPad {
  public:
    enum class Answer : u8 { None, Submit, Cancel };
    static constexpr int Rows = 6, Columns = 4;
    // 開いた時に触れていた指は、離すまで使わない。
    void Open(const char *label, s32 value, s32 min, s32 max, Format format, u32 now);
    void Close(u32 now); // 何度呼んでもよい
    bool Active() const { return open_; }
    bool Visible(u32 now) const { return open_ || !amount_.Done(now); }
    // dirs は上・下・左・右の順のビット。
    Answer Step(unsigned dirs, bool press, bool cancel, bool touching, int x, int y);
    s32 Value() const; // 範囲に収めた値
    const char *Text() const { return text_; }
    bool Hex() const { return hex_; }
    void Draw(Surface &surface, u32 now) const;
    static Rect KeyRect(int row, int column);

  private:
    enum class Key : u8 { None, Digit, Point, Sign, Base, Erase, Cancel, Submit };
    struct Spec { Key key; char digit; };
    static Spec At(int row, int column);
    static int Count(int row) { return row == Rows - 1 ? 2 : Columns; }
    bool Enabled(Spec key) const;
    Answer Press(Spec key);
    double Parse() const;

    const char *label_ = "";
    s32 min_ = 0, max_ = 0;
    Format format_ = Format::Decimal;
    bool open_ = false, hex_ = false, touched_ = false;
    int row_ = 0, column_ = 0;
    char text_[24]{};
    motion::Tween amount_;
};
} // namespace gohan::menu
