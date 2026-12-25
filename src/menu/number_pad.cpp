#include "menu/number_pad.hpp"
#include "menu/paint.hpp"
#include "menu/value_text.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace gohan::menu {
namespace {
constexpr u32 FadeMs = 180;
constexpr int Left = 12, Width = 296, KeyTop = 74, KeyPitch = 24, KeyHeight = 21, KeyGap = 3;
constexpr int MainHeight = 9, NumericHeight = 7; // 字面の高さ
constexpr std::size_t MaxChars = 20;
constexpr Rect Window{2, 2, 316, 236}, Band{6, 6, 308, 13}, Field{Left, 25, Width, 30};
int TextY(int y, int height, bool numeric) { return y + (height - (numeric ? NumericHeight : MainHeight) + 1) / 2; }
} // namespace

Rect NumberPad::KeyRect(int row, int column) {
    const int n = Count(row), w = (Width - KeyGap * (n - 1)) / n;
    return {Left + (Width - (w * n + KeyGap * (n - 1))) / 2 + column * (w + KeyGap), KeyTop + row * KeyPitch, w, KeyHeight};
}
NumberPad::Spec NumberPad::At(int row, int column) {
    constexpr char Digits[4][Columns + 1] = {"789A", "456B", "123C", "0DEF"};
    if (row < 4) return {Key::Digit, Digits[row][column]};
    constexpr Key Edit[] = {Key::Sign, Key::Point, Key::Base, Key::Erase};
    if (row == 4) return {Edit[column], 0};
    return {column ? Key::Submit : Key::Cancel, 0};
}
bool NumberPad::Enabled(Spec key) const {
    switch (key.key) {
    case Key::Digit: return hex_ || key.digit <= '9';
    case Key::Point: return !hex_ && format_ == Format::Decimal1;
    case Key::Sign: return !hex_ && min_ < 0;
    case Key::Base: return hex_ || format_ != Format::Decimal1;
    default: return key.key != Key::None;
    }
}
void NumberPad::Open(const char *label, s32 value, s32 min, s32 max, Format format, u32 now) {
    label_ = label;
    min_ = min;
    max_ = max;
    format_ = format;
    hex_ = format == Format::Hex;
    row_ = column_ = 0;
    touched_ = open_ = true;
    if (hex_) std::snprintf(text_, sizeof(text_), value < 0 ? "-%llX" : "%llX", static_cast<unsigned long long>(value < 0 ? -static_cast<long long>(value) : value));
    else FormatNumber(format, value, text_, sizeof(text_));
    // 小数の「.0」は付けない（続けて打つ時に邪魔になる）。
    if (const auto n = std::strlen(text_); format == Format::Decimal1 && n > 2 && !std::strcmp(text_ + n - 2, ".0")) text_[n - 2] = 0;
    amount_.Go(1, now, FadeMs);
}
void NumberPad::Close(u32 now) {
    if (!open_) return;
    open_ = false;
    amount_.Go(0, now, FadeMs);
}
double NumberPad::Parse() const {
    char *end = nullptr;
    const double v = hex_ ? static_cast<double>(std::strtoll(text_, &end, 16)) : std::strtod(text_, &end);
    if (end == text_ || *end) return min_ / (format_ == Format::Decimal1 ? 10.0 : 1.0);
    return v;
}
s32 NumberPad::Value() const {
    const double scaled = Parse() * (format_ == Format::Decimal1 ? 10.0 : 1.0);
    return static_cast<s32>(std::floor(std::clamp(scaled, static_cast<double>(min_), static_cast<double>(max_)) + 0.5));
}
NumberPad::Answer NumberPad::Press(Spec key) {
    if (!Enabled(key)) return Answer::None;
    std::size_t n = std::strlen(text_);
    const auto add = [&](char c) {
        if (n >= MaxChars) return;
        text_[n] = c;
        text_[n + 1] = 0;
    };
    switch (key.key) {
    case Key::Digit:
        if (!std::strcmp(text_, "0")) n = 0;
        add(key.digit);
        break;
    case Key::Point: if (!std::strchr(text_, '.')) add('.'); break;
    case Key::Erase:
        if (n > 1) text_[n - 1] = 0;
        else std::strcpy(text_, "0");
        break;
    case Key::Sign:
        if (text_[0] == '-') std::memmove(text_, text_ + 1, n);
        else if (n < MaxChars) { std::memmove(text_ + 1, text_, n + 1); text_[0] = '-'; }
        break;
    case Key::Base: {
        const auto v = static_cast<long long>(std::clamp(Parse(), -2147483648.0, 2147483647.0));
        hex_ = !hex_;
        row_ = column_ = 0;
        if (hex_) std::snprintf(text_, sizeof(text_), v < 0 ? "-%llX" : "%llX", static_cast<unsigned long long>(v < 0 ? -v : v));
        else std::snprintf(text_, sizeof(text_), "%lld", v);
        break;
    }
    case Key::Cancel: return Answer::Cancel;
    case Key::Submit: return Answer::Submit;
    case Key::None: break;
    }
    return Answer::None;
}
NumberPad::Answer NumberPad::Step(unsigned dirs, bool press, bool cancel, bool touching, int x, int y) {
    const bool tap = touching && !touched_;
    touched_ = touching;
    if (!open_) return Answer::None;
    if (cancel) return Answer::Cancel;
    if (dirs) {
        row_ = (row_ + bool(dirs & 2u) - bool(dirs & 1u) + Rows) % Rows;
        const int n = Count(row_);
        if (dirs & 12u) column_ = (std::min(column_, n - 1) + bool(dirs & 8u) - bool(dirs & 4u) + n) % n;
        column_ = std::min(column_, n - 1);
    }
    if (tap)
        for (int row = 0; row < Rows; ++row)
            for (int column = 0; column < Count(row); ++column) {
                if (!KeyRect(row, column).Contains(x, y)) continue;
                const auto key = At(row, column);
                if (!Enabled(key)) return Answer::None;
                row_ = row;
                column_ = column;
                return Press(key);
            }
    return press ? Press(At(row_, column_)) : Answer::None;
}
void NumberPad::Draw(Surface &surface, u32 now) const {
    const float amount = amount_.At(now);
    if (amount <= 0) return;
    FadedSurface s(surface, amount);
    s.Fill({0, 0, 320, 240}, ca::Color::Dim);
    Paper(s, Window, 1, "notice.window");
    s.Box(Band, "band3");
    s.Text(Band.x + 6, TextY(Band.y, Band.h, false), "数値入力", ca::Color::Band::Text);
    const char *base = hex_ ? "HEX" : "DEC";
    s.Text(Band.x + Band.w - 6 - s.Measure(base), TextY(Band.y, Band.h, false), base, ca::Color::Band::Text);
    s.Box(Field, "box");
    char line[64];
    std::snprintf(line, sizeof(line), hex_ ? "0x%s" : "%s", text_);
    const int value_x = Field.x + Field.w - 10 - s.Measure(line, true);
    s.Text(value_x, TextY(Field.y, Field.h, true), line, ca::Color::Text, true);
    char label[kLineBytes];
    s.Text(Field.x + 10, TextY(Field.y, Field.h, false), Trim(s, label_, value_x - Field.x - 18, label, sizeof(label)), ca::Color::Sub);
    int x = Left + 2;
    const auto range = [&](const char *name, s32 v) {
        s.Text(x, 60, name, ca::Color::Sub);
        x += s.Measure(name) + 4;
        if (hex_) std::snprintf(line, sizeof(line), v < 0 ? "0x-%llX" : "0x%llX", static_cast<unsigned long long>(v < 0 ? -static_cast<long long>(v) : v));
        else FormatNumber(format_ == Format::Hex ? Format::Decimal : format_, v, line, sizeof(line));
        s.Text(x, 61, line, ca::Color::Sub, true);
        x += s.Measure(line, true) + 12;
    };
    range("MIN", min_);
    range("MAX", max_);
    for (int row = 0; row < Rows; ++row)
        for (int column = 0; column < Count(row); ++column) {
            const auto key = At(row, column);
            const auto r = KeyRect(row, column);
            const bool enabled = Enabled(key), selected = row == row_ && column == column_, submit = key.key == Key::Submit;
            // 使えないキーを選んでいる時も、場所が分かるように縁だけの形のまま字を濃くする。
            s.Box(r, !enabled ? "pad.off" : selected ? "pad.sel" : submit ? "pad.on" : "pad.key");
            const char digit[2] = {key.digit, 0};
            const char *text = digit;
            switch (key.key) {
            case Key::Point: text = "."; break;
            case Key::Sign: text = "+/-"; break;
            case Key::Base: text = hex_ ? "DEC" : "HEX"; break;
            case Key::Erase: text = "消"; break;
            case Key::Cancel: text = "取消"; break;
            case Key::Submit: text = "決定"; break;
            default: break;
            }
            const bool numeric = key.key == Key::Digit || key.key == Key::Point, lit = enabled && selected;
            const u32 colour = !enabled ? (selected ? ca::Color::Sub : ca::Color::Disabled::Text) : lit ? ca::Color::Sel::Text : submit ? ca::Color::Band::Text : ca::Color::Text;
            Ink(s, r.x + (r.w - s.Measure(text, numeric) + 1) / 2, TextY(r.y, r.h, numeric), text, lit, colour, numeric);
        }
}
} // namespace gohan::menu
