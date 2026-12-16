#include "menu/desktop_dialog.hpp"
#include "menu/desktop_style.hpp"
#include "menu/hotkey.hpp"
#include "menu/value_text.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace gohan::menu::desktop {
namespace {
using SRect = gohan::menu::Rect;
using namespace style;

// 寸法（上画面の窓）。
constexpr int kTitle = 16, kPad = 8, kRowPitch = 16, kRowHeight = 15, kButtonH = 15;
constexpr int kTopKeyW = 32, kTopKeyH = 15, kTopGap = 3, kTopPitch = 18, kColumns = 5;
// 下画面の数字のキー。
constexpr int kBottomKeyW = 56, kBottomKeyH = 28, kBottomGap = 6, kBottomPitch = 32, kBottomLeft = 8, kBottomTop = 44;
constexpr int kScreenW = 400, kBottomW = 320, kBottomH = 240; // 上の窓はタスクバー（kTaskbarTop）より上に置く

void FillRect(Surface &s, const Rect &r, u32 c) { s.Fill(SRect{r.x, r.y, r.width, r.height}, c); }
void Frame(Surface &s, const Rect &r, u32 c) { s.Outline(SRect{r.x, r.y, r.width, r.height}, c); }
void Centered(Surface &s, const Rect &r, const char *text, u32 color) {
    s.Text(r.x + (r.width - s.Measure(text)) / 2, r.y + (r.height - 9) / 2, text, color);
}
s32 Clamp(s32 v, s32 lo, s32 hi) { return v < lo ? lo : v > hi ? hi : v; }
} // namespace

Format InputDialog::ValueFormat() const {
    if (!def_) return Format::Decimal;
    return ui_ == UiKind::TriggerInput && def_->input == InputKind::Hex ? Format::Hex : def_->format;
}

void InputDialog::Sync(const Engine &engine) {
    const UiRequest request = engine.Ui();
    const DialogKind dialog = engine.Dialog();
    const bool input = request.kind == UiKind::Number || request.kind == UiKind::Slider ||
                       request.kind == UiKind::TriggerInput || request.kind == UiKind::List ||
                       request.kind == UiKind::CheckList;
    if (dialog == DialogKind::None && !input) {
        kind_ = Kind::None;
        bottom_ = dragging_ = touching_ = false;
        return;
    }
    const u16 item = dialog != DialogKind::None ? engine.DialogItem() : request.item;
    if (Active() && dialog_ == dialog && ui_ == (dialog != DialogKind::None ? UiKind::None : request.kind) && item_ == item) return;
    Begin(engine);
}

void InputDialog::Begin(const Engine &engine) {
    dialog_ = engine.Dialog();
    ui_ = dialog_ != DialogKind::None ? UiKind::None : engine.Ui().kind;
    item_ = dialog_ != DialogKind::None ? engine.DialogItem() : engine.Ui().item;
    def_ = item_ != kNoItem && item_ < engine.Count() ? &engine.Def(item_) : nullptr;
    bottom_ = dragging_ = touching_ = false;
    fresh_ = true;
    touch_key_ = -1;
    index_ = top_ = 0;
    if (dialog_ != DialogKind::None) {
        // 確認: 一覧の確認と同じ文言。
        kind_ = Kind::Confirm;
        std::snprintf(title_, sizeof(title_), "%s", "確認");
        yes_ = "適用";
        switch (dialog_) {
        case DialogKind::Close: std::snprintf(message_, sizeof(message_), "%s", "変更を適用しますか？"); break;
        case DialogKind::ApplyAll: std::snprintf(message_, sizeof(message_), "%s", "全ての変更を適用しますか？"); break;
        case DialogKind::RevertAll: std::snprintf(message_, sizeof(message_), "%s", "全ての変更を戻しますか？"); yes_ = "戻す"; break;
        case DialogKind::Action:
            std::snprintf(message_, sizeof(message_), "%sを実行しますか？", def_ ? def_->label : "");
            yes_ = "実行";
            break;
        case DialogKind::Erase: std::snprintf(message_, sizeof(message_), "%s", "保存を全て消しますか？"); yes_ = "消す"; break;
        case DialogKind::Ask: std::snprintf(message_, sizeof(message_), "%s", engine.AskText()); yes_ = engine.AskYes(); break;
        case DialogKind::None: break;
        }
    } else {
        std::snprintf(title_, sizeof(title_), "%s", def_ ? def_->label : "");
        const ItemState &state = engine.State(item_);
        switch (ui_) {
        case UiKind::Number:
        case UiKind::Slider:
            kind_ = Kind::Number;
            min_ = def_->min; max_ = def_->max; step_ = def_->step > 0 ? def_->step : 1;
            value_ = Clamp(state.value, min_, max_);
            break;
        case UiKind::TriggerInput:
            kind_ = Kind::Number;
            min_ = def_->min; max_ = def_->max; step_ = 1;
            if (max_ <= min_) { min_ = 0; max_ = def_->input == InputKind::Hex ? 0xFFFF : 99999; }
            value_ = Clamp(def_->def, min_, max_);
            break;
        case UiKind::List:
            kind_ = Kind::List;
            count_ = def_->option_count;
            index_ = state.value >= 0 && state.value < count_ ? state.value : 0;
            break;
        case UiKind::CheckList:
            kind_ = Kind::Check;
            count_ = def_->option_count;
            mask_ = static_cast<u32>(state.value);
            immediate_ = def_->apply == ApplyKind::Immediate;
            break;
        default: kind_ = Kind::None; return;
        }
    }
    ShowValue();
    Layout();
}

void InputDialog::AddKey(char code, const char *label, Rect top, Rect bottom, bool enabled) {
    if (key_count_ >= kMaxKeys) return;
    Key &k = keys_[key_count_++];
    k.code = code;
    std::snprintf(k.label, sizeof(k.label), "%s", label);
    k.top = top;
    k.bottom = bottom;
    k.enabled = enabled;
}

void InputDialog::Layout() {
    key_count_ = 0;
    int width = 192, height = 0;
    if (kind_ == Kind::Number) {
        const Format format = ValueFormat();
        const bool hex = format == Format::Hex, dec1 = format == Format::Decimal1;
        // 数字のキー: 上画面と下画面で同じ並び（5 列）。最後の行は取消と決定。
        struct Spec { char code; const char *label; int row, col, span; bool enabled; };
        Spec specs[24];
        int n = 0, row = 0;
        const auto add = [&](char code, const char *label, int r, int c, int span = 1, bool enabled = true) {
            specs[n++] = {code, label, r, c, span, enabled};
        };
        add('7', "7", 0, 0); add('8', "8", 0, 1); add('9', "9", 0, 2); add('b', "BS", 0, 3); add('x', "C", 0, 4);
        add('4', "4", 1, 0); add('5', "5", 1, 1); add('6', "6", 1, 2); add('-', "+/-", 1, 3, 1, min_ < 0); add('.', ".", 1, 4, 1, dec1);
        add('1', "1", 2, 0); add('2', "2", 2, 1); add('3', "3", 2, 2); add('0', "0", 2, 3, 2);
        row = 3;
        if (hex) {
            add('A', "A", 3, 0); add('B', "B", 3, 1); add('C', "C", 3, 2); add('D', "D", 3, 3); add('E', "E", 3, 4);
            add('F', "F", 4, 0);
            row = 5;
        }
        add('c', "キャンセル", row, 0, 2); add('o', "決定", row, 2, 3);
        const int rows = row + 1;
        height = kTitle + 4 + kRowHeight + 6 + 13 + 6 + rows * kTopPitch + 4;
        rect_ = {(kScreenW - width) / 2, std::max(4, (kTaskbarTop - height) / 2), width, height};
        field_ = {rect_.x + kPad, rect_.y + kTitle + 4, width - kPad * 2, kRowHeight};
        const int grid_left = rect_.x + (width - (kColumns * kTopKeyW + (kColumns - 1) * kTopGap)) / 2;
        const int grid_top = rect_.y + kTitle + 4 + kRowHeight + 6 + 13 + 6;
        for (int i = 0; i < n; ++i) {
            const Spec &s = specs[i];
            const Rect top{grid_left + s.col * (kTopKeyW + kTopGap), grid_top + s.row * kTopPitch,
                           s.span * kTopKeyW + (s.span - 1) * kTopGap, kTopKeyH};
            const Rect bottom{kBottomLeft + s.col * (kBottomKeyW + kBottomGap), kBottomTop + s.row * kBottomPitch,
                              s.span * kBottomKeyW + (s.span - 1) * kBottomGap, kBottomKeyH};
            AddKey(s.code, s.label, top, bottom, s.enabled);
        }
        return;
    }
    const auto buttons = [&](int bottom_y) {
        // 右下にボタン（決定・取消）。
        const int w = 56;
        int x = rect_.x + rect_.width - kPad - w;
        if (kind_ == Kind::List || (kind_ == Kind::Check && immediate_)) {
            AddKey('c', kind_ == Kind::List ? "キャンセル" : "閉じる", {x, bottom_y, w, kButtonH}, {});
            return;
        }
        AddKey('c', "キャンセル", {x, bottom_y, w, kButtonH}, {});
        x -= w + 4;
        AddKey('o', kind_ == Kind::Confirm ? yes_ : "決定", {x, bottom_y, w, kButtonH}, {});
    };
    if (kind_ == Kind::Confirm) {
        width = 200;
        height = kTitle + 8 + 24 + 8 + kButtonH + kPad;
    } else {
        width = 180;
        const int rows = std::min<int>(count_, kMaxRows);
        height = kTitle + 4 + rows * kRowPitch + 6 + kButtonH + kPad;
    }
    rect_ = {(kScreenW - width) / 2, std::max(4, (kTaskbarTop - height) / 2), width, height};
    buttons(rect_.y + height - kPad - kButtonH);
}

void InputDialog::ShowValue() {
    if (kind_ != Kind::Number) return;
    FormatNumber(ValueFormat(), value_, text_, sizeof(text_));
}

void InputDialog::SetValue(s32 value) { value_ = Clamp(value, min_, max_); }

s32 InputDialog::Parse() const {
    const Format format = ValueFormat();
    const char *p = text_;
    bool negative = false;
    if (*p == '-') { negative = true; ++p; }
    long long v = 0;
    if (format == Format::Hex) {
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
        for (; *p; ++p) {
            const int d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
            if (d < 0) break;
            v = v * 16 + d;
            if (v > 2147483647LL) break;
        }
    } else {
        int decimals = -1; // 小数点の後の桁数（Decimal1 は 1 桁まで）
        for (; *p; ++p) {
            if (*p == '.') { if (decimals < 0) decimals = 0; continue; }
            if (*p < '0' || *p > '9') break;
            if (decimals >= 1) continue;
            v = v * 10 + (*p - '0');
            if (decimals >= 0) ++decimals;
            if (v > 999999999) break;
        }
        if (format == Format::Decimal1 && decimals <= 0) v *= 10;
    }
    const long long signed_value = negative ? -v : v;
    return Clamp(static_cast<s32>(std::clamp<long long>(signed_value, -2147483647LL, 2147483647LL)), min_, max_);
}

void InputDialog::Type(Engine &engine, char code, u32 now) {
    if (code == 'o') return Finish(engine, now);
    if (code == 'c') return Cancel(engine);
    std::size_t len = std::strlen(text_);
    const bool hex = ValueFormat() == Format::Hex;
    if ((code >= '0' && code <= '9') || (code >= 'A' && code <= 'F')) {
        if (fresh_) { text_[0] = 0; len = 0; fresh_ = false; }
        if (len + 1 < sizeof(text_) && len < (hex ? 8u : 10u)) { text_[len] = code; text_[len + 1] = 0; }
    } else if (code == 'b') {
        fresh_ = false;
        if (len) text_[len - 1] = 0;
    } else if (code == 'x') {
        fresh_ = false;
        text_[0] = 0;
    } else if (code == '-') {
        if (fresh_) { text_[0] = 0; len = 0; fresh_ = false; }
        if (text_[0] == '-') std::memmove(text_, text_ + 1, len);
        else if (len + 1 < sizeof(text_)) { std::memmove(text_ + 1, text_, len + 1); text_[0] = '-'; }
    } else if (code == '.') {
        if (fresh_) { std::snprintf(text_, sizeof(text_), "%s", "0"); fresh_ = false; len = 1; }
        if (!std::strchr(text_, '.') && len + 1 < sizeof(text_)) { text_[len] = '.'; text_[len + 1] = 0; }
    }
    value_ = Parse(); // スライダーの位置（入力欄の字はそのまま）
}

void InputDialog::Finish(Engine &engine, u32 now) {
    if (kind_ == Kind::Confirm) engine.Confirm(true, now);
    else if (kind_ == Kind::Number) engine.SubmitUi(Parse(), now);
    else if (kind_ == Kind::List) engine.SubmitUi(index_, now);
    else if (kind_ == Kind::Check) engine.SubmitUi(static_cast<s32>(mask_), now);
    kind_ = Kind::None;
    bottom_ = false;
}

void InputDialog::Cancel(Engine &engine) {
    if (kind_ == Kind::Confirm) engine.Confirm(false, 0);
    else engine.CancelUi();
    kind_ = Kind::None;
    bottom_ = false;
}

int InputDialog::RowAt(int x, int y) const {
    const int top = rect_.y + kTitle + 4;
    const int rows = std::min<int>(count_, kMaxRows);
    if (x < rect_.x + 4 || x >= rect_.x + rect_.width - 4 || y < top || y >= top + rows * kRowPitch) return -1;
    if ((y - top) % kRowPitch >= kRowHeight) return -1;
    const int i = top_ + (y - top) / kRowPitch;
    return i < count_ ? i : -1;
}

Rect InputDialog::SliderTrack() const {
    return {rect_.x + kPad + 3, rect_.y + kTitle + 4 + kRowHeight + 6 + 5, rect_.width - kPad * 2 - 6, 3};
}

void InputDialog::Click(Engine &engine, int x, int y, u32 now) {
    if (!Active() || !rect_.Contains(x, y)) return;
    if (kind_ == Kind::Number && field_.Contains(x, y)) {
        bottom_ = !bottom_; // 入力欄: 下画面の数字のキーを出す・しまう
        fresh_ = true;
        return;
    }
    for (unsigned i = 0; i < key_count_; ++i)
        if (keys_[i].enabled && keys_[i].top.Contains(x, y)) return Type(engine, keys_[i].code, now);
    if (kind_ == Kind::List || kind_ == Kind::Check) {
        const int row = RowAt(x, y);
        if (row < 0) return;
        index_ = row;
        if (kind_ == Kind::List) return Finish(engine, now);
        mask_ ^= 1u << row;
        if (immediate_) engine.EditUi(static_cast<s32>(mask_));
    }
}

bool InputDialog::Press(int x, int y) {
    if (!Active() || kind_ != Kind::Number || max_ <= min_) return false;
    const Rect t = SliderTrack();
    if (x < t.x - 4 || x >= t.x + t.width + 4 || y < t.y - 6 || y > t.y + 8) return false;
    dragging_ = true;
    Drag(x);
    return true;
}

void InputDialog::Drag(int x) {
    if (!dragging_) return;
    const Rect t = SliderTrack();
    const float ratio = std::clamp(static_cast<float>(x - t.x) / static_cast<float>(std::max(1, t.width - 1)), 0.0f, 1.0f);
    const long long span = static_cast<long long>(max_) - min_;
    const long long steps = static_cast<long long>(ratio * static_cast<float>(span) / step_ + 0.5f);
    SetValue(static_cast<s32>(std::min<long long>(max_, min_ + steps * step_)));
    ShowValue();
    fresh_ = true;
}

void InputDialog::Keys(Engine &engine, u16 pressed, u32 now) {
    if (!Active() || !pressed) return;
    // 複数選択の B は取消でなく決定（入れた値は適用待ち）。
    if ((pressed & key::B) && kind_ == Kind::Check && !immediate_) return Finish(engine, now);
    if (pressed & key::B) return Cancel(engine);
    if (kind_ == Kind::Number) {
        if (pressed & (key::Left | key::Right)) {
            SetValue(value_ + ((pressed & key::Right) ? step_ : -step_));
            ShowValue();
            fresh_ = true;
        }
        if (pressed & key::A) Finish(engine, now);
        return;
    }
    if (kind_ == Kind::Confirm) {
        if (pressed & key::A) Finish(engine, now);
        return;
    }
    if (count_ > 0) {
        if (pressed & key::Up) index_ = index_ > 0 ? index_ - 1 : count_ - 1;
        if (pressed & key::Down) index_ = index_ + 1 < count_ ? index_ + 1 : 0;
        const int rows = std::min<int>(count_, kMaxRows);
        if (index_ < top_) top_ = index_;
        if (index_ >= top_ + rows) top_ = index_ - rows + 1;
    }
    if (pressed & key::A) {
        if (kind_ == Kind::List) return Finish(engine, now);
        mask_ ^= 1u << index_;
        if (immediate_) engine.EditUi(static_cast<s32>(mask_));
    }
    if (kind_ == Kind::Check && !immediate_ && (pressed & key::X)) Finish(engine, now);
}

void InputDialog::Touch(Engine &engine, bool touching, int x, int y, u32 now) {
    if (!BottomKeypad()) { touching_ = false; return; }
    const auto at = [&]() {
        for (unsigned i = 0; i < key_count_; ++i)
            if (keys_[i].enabled && keys_[i].bottom.Contains(x, y)) return static_cast<int>(i);
        return -1;
    };
    if (touching && !touching_) touch_key_ = at();
    if (!touching && touching_ && touch_key_ >= 0) {
        // 離した所は最後に触れていた所（離した瞬間の座標は 0 なので、触れていた間のキーで決める）。
        Type(engine, keys_[touch_key_].code, now);
        touch_key_ = -1;
    }
    if (touching && touching_ && at() != touch_key_) touch_key_ = -1; // 指がキーから外れたら打たない
    touching_ = touching;
}

void InputDialog::Paint(Surface &s, int cx, int cy) const {
    if (!Active()) return;
    const Rect &r = rect_;
    // 後ろの窓を少し暗くして、入力の窓が前にある事を示す。
    s.Fill(SRect{0, 0, kScreenW, 240}, Argb(70, 0, 0, 0));
    FillRect(s, r, WithAlpha(kPanel, 245));
    Frame(s, r, WithAlpha(kText, 90));
    FillRect(s, {r.x + 1, r.y + 1, r.width - 2, kTitle - 1}, kTitleBand);
    char trimmed[kLineBytes];
    s.Text(r.x + 7, r.y + 4, Trim(s, title_, r.width - 14, trimmed, sizeof(trimmed)), kText);
    if (kind_ == Kind::Number) {
        // 入力欄（クリックで下画面の数字のキー）。下画面に出している間は青い縁と、末尾の印。
        FillRect(s, field_, kField);
        Frame(s, field_, bottom_ ? kAccent : (field_.Contains(cx, cy) ? kSub : kEdge));
        char shown[24];
        std::snprintf(shown, sizeof(shown), "%s%s", text_, bottom_ ? "_" : "");
        s.Text(field_.x + 5, field_.y + kTextDrop, shown, fresh_ ? kSelText : kPending);
        char range[48], lo[16], hi[16];
        FormatNumber(ValueFormat(), min_, lo, sizeof(lo));
        FormatNumber(ValueFormat(), max_, hi, sizeof(hi));
        std::snprintf(range, sizeof(range), "%s - %s", lo, hi);
        s.Text(field_.x + field_.width - 5 - s.Measure(range), field_.y + kTextDrop, range, kSub);
        // スライダー
        const Rect t = SliderTrack();
        FillRect(s, t, kEdge);
        const float ratio = max_ > min_ ? static_cast<float>(value_ - min_) / static_cast<float>(max_ - min_) : 0.0f;
        const int knob = t.x + static_cast<int>(ratio * static_cast<float>(t.width - 1));
        if (knob > t.x) FillRect(s, {t.x, t.y, knob - t.x, t.height}, kAccent);
        FillRect(s, {knob - 3, t.y - 4, 7, 11}, dragging_ ? kAccent : kSelText);
        Frame(s, {knob - 3, t.y - 4, 7, 11}, kEdge);
    } else if (kind_ == Kind::Confirm) {
        char lines[2][kLineBytes];
        const int n = Wrap(s, message_, r.width - kPad * 2, lines, 2, nullptr);
        for (int i = 0; i < n; ++i) s.Text(r.x + kPad, r.y + kTitle + 8 + i * 12, lines[i], kText);
    } else {
        const int top = r.y + kTitle + 4, rows = std::min<int>(count_, kMaxRows);
        const int hover = RowAt(cx, cy);
        for (int i = 0; i < rows; ++i) {
            const int item = top_ + i;
            const Rect row{r.x + 3, top + i * kRowPitch, r.width - 6, kRowHeight};
            if (item == hover || item == index_) FillRect(s, row, kHover);
            const char *label = def_ && item < def_->option_count ? def_->options[item] : "";
            if (kind_ == Kind::Check) {
                const bool on = (mask_ >> item) & 1u;
                s.Sprite(row.x + 6, row.y + 3, on ? "check.on.blue" : "check.off", 0xFFFFFFFFu);
                s.Text(row.x + 20, row.y + kTextDrop, label, kText);
            } else {
                s.Text(row.x + 8, row.y + kTextDrop, label, item == index_ ? kSelText : kText);
            }
        }
        if (count_ > rows) { // まだ下・上がある印
            if (top_ > 0) s.Sprite(r.x + r.width / 2 - 2, top - 3, "arrow_u", kSub);
            if (top_ + rows < count_) s.Sprite(r.x + r.width / 2 - 2, top + rows * kRowPitch, "arrow_d", kSub);
        }
    }
    for (unsigned i = 0; i < key_count_; ++i) {
        const Key &k = keys_[i];
        const bool lit = k.enabled && k.top.Contains(cx, cy);
        const bool main = k.code == 'o';
        FillRect(s, k.top, lit ? WithAlpha(kAccent, 90) : kField);
        Frame(s, k.top, !k.enabled ? kEdge : main ? kAccent : kSub);
        Centered(s, k.top, k.label, !k.enabled ? kDisabled : main ? kAccent : kSelText);
    }
}

void InputDialog::PaintBottom(Surface &s) const {
    if (!BottomKeypad()) return;
    s.Fill(SRect{0, 0, kBottomW, kBottomH}, WithAlpha(kPanel, 235));
    const Rect field{kBottomLeft, 8, kBottomW - kBottomLeft * 2, 28};
    // 下画面の板は 48 枚まで。縁は描かず、塗りの色の差だけで見せる。
    FillRect(s, field, kField);
    FillRect(s, {field.x, field.y + field.height - 2, field.width, 2}, kAccent);
    char shown[24];
    std::snprintf(shown, sizeof(shown), "%s_", text_);
    s.Text(field.x + 8, field.y + (field.height - 9) / 2, shown, fresh_ ? kSelText : kPending);
    char trimmed[kLineBytes];
    const auto label = Trim(s, title_, 140, trimmed, sizeof(trimmed));
    s.Text(field.x + field.width - 8 - s.Measure(label), field.y + (field.height - 9) / 2, label, kSub);
    for (unsigned i = 0; i < key_count_; ++i) {
        const Key &k = keys_[i];
        if (k.bottom.width <= 0) continue;
        const bool held = touching_ && static_cast<int>(i) == touch_key_;
        const bool main = k.code == 'o';
        const u32 fill = held ? WithAlpha(kAccent, 160) : !k.enabled ? WithAlpha(kField, 120)
                       : main ? WithAlpha(kAccent, 70) : Argb(220, 0x2A, 0x30, 0x38);
        FillRect(s, k.bottom, fill);
        Centered(s, k.bottom, k.label, !k.enabled ? kDisabled : kSelText);
    }
}
} // namespace gohan::menu::desktop
