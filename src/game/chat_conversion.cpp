#include "game/chat_conversion.hpp"
#include <algorithm>
#include <cstring>

namespace gohan::game::chat {
namespace {
using generated::TextManager;
// 生成の型に名前の無い欄: 選択の起点・選択中の印・最後に触れた位置（-1 で無し）。
int Anchor(const TextManager *tm) { int v; std::memcpy(&v, tm->unk_1C, sizeof(v)); return v; }
void SetAnchor(TextManager *tm, int v) { std::memcpy(tm->unk_1C, &v, sizeof(v)); }
bool Selecting(const TextManager *tm) { return tm->unk_1C[4] != 0; }
void ClearSelection(TextManager *tm, int cursor) {
    const int none = -1;
    tm->unk_1C[4] = 0;
    SetAnchor(tm, cursor);
    std::memcpy(tm->unk_88 + 8, &none, sizeof(none));
}
struct Range { int start = 0, length = 0; bool selection = false; };
Range Target(const TextManager *tm) {
    if (tm->romaji_pending > 0) return {tm->cursor - tm->romaji_pending, tm->romaji_pending, false};
    const int anchor = Anchor(tm);
    if (!Selecting(tm) || anchor == tm->cursor) return {};
    const int first = std::min(anchor, tm->cursor), last = std::max(anchor, tm->cursor);
    if (first < 0 || last > tm->length) return {};
    return {first, last - first, true};
}
} // namespace

bool Conversion::Sane(const TextManager *tm) const {
    return calls_.valid(tm) && calls_.valid(tm->buffer) && tm->max_length > 0 && tm->max_length <= 1024 &&
           tm->cursor >= 0 && tm->cursor <= tm->length && tm->romaji_pending >= 0 && tm->romaji_pending <= tm->cursor &&
           tm->length <= tm->max_length + tm->romaji_pending;
}
std::uint32_t Conversion::TargetKey(const TextManager *tm) const {
    if (!Sane(tm)) return 0;
    const auto range = Target(tm);
    if (range.length <= 0 || range.length > int(ReadingLimit) || range.start + range.length > tm->length) return 0;
    std::uint32_t hash = 2166136261u;
    const auto mix = [&](std::uint32_t value) { hash = (hash ^ value) * 16777619u; };
    if (range.selection) hash ^= 0x5E1u;
    mix(static_cast<std::uint32_t>(range.start));
    mix(static_cast<std::uint32_t>(range.length));
    for (int i = 0; i < range.length; ++i) mix(tm->buffer[range.start + i]);
    return hash ? hash : 1;
}
bool Conversion::AllSelected(const TextManager *tm) const {
    return Sane(tm) && Selecting(tm) && tm->length > 0 && std::min(Anchor(tm), tm->cursor) == 0 &&
           std::max(Anchor(tm), tm->cursor) == tm->length;
}
int Conversion::StepPosition(const TextManager *tm, int direction) {
    const int anchor = Anchor(tm);
    if (Selecting(tm) && anchor != tm->cursor)
        return direction < 0 ? std::min(anchor, tm->cursor) : std::max(anchor, tm->cursor);
    return tm->cursor + direction;
}
bool Conversion::Consistent(const TextManager *tm) const {
    if (tm != owner_ || !Sane(tm)) return false;
    const auto range = Target(tm);
    return range.length > 0 && range.selection == selection_ && range.start == start_ && range.length == length_;
}
bool Conversion::Composed(const TextManager *tm) const {
    return tm && tm == composed_ && Sane(tm) && composed_length_ > 0 && tm->romaji_pending == composed_length_ &&
           tm->cursor == composed_cursor_;
}
void Conversion::Track(const TextManager *tm, bool composed) {
    composed_ = composed && Sane(tm) ? tm : nullptr;
    if (!composed_) return;
    composed_cursor_ = tm->cursor;
    composed_length_ = tm->romaji_pending;
}
void Conversion::End(TextManager *tm) {
    if (state_ == State::Chosen && applied_ && Consistent(tm)) tm->romaji_pending = tm->romaji_commit_extra = 0;
    state_ = State::Idle;
}
void Conversion::Release(TextManager *tm) {
    End(tm);
    if (Composed(tm)) tm->romaji_pending = tm->romaji_commit_extra = 0;
    composed_ = nullptr;
}
Conversion::Start Conversion::Begin(TextManager *tm) {
    if (!Sane(tm)) return Start::NoField;
    calls_.finish_key(tm);
    const auto range = Target(tm);
    if (range.length <= 0 || range.start + range.length > tm->length) return Start::NoTarget;
    if (range.length > int(ReadingLimit)) return Start::TooLong;
    for (int i = 0; i < range.length; ++i) reading_[i] = static_cast<char16_t>(tm->buffer[range.start + i]);
    reading_length_ = std::size_t(range.length);
    start_ = range.start;
    length_ = range.length;
    selection_ = range.selection; // 選択は、候補を入れる時まで変えない
    composed_reading_ = range.selection || Composed(tm);
    owner_ = tm;
    applied_ = false;
    state_ = State::Reading;
    return Start::Ok;
}
// ゲーム自身のローマ字の変換と同じ手順（範囲を消し、1 字ずつ入れる）。字ごとの声もゲームと同じ。
bool Conversion::Replace(TextManager *tm, std::span<const char16_t> text) {
    calls_.remove(tm, start_, length_);
    tm->romaji_pending = 0;
    std::size_t done = 0;
    while (done < text.size() && calls_.insert(tm, text[done], start_ + int(done))) ++done;
    tm->romaji_commit_extra = 0;
    tm->romaji_pending = length_ = int(done);
    return done == text.size();
}
void Conversion::Apply(TextManager *tm, std::span<const char16_t> text) {
    if (state_ == State::Idle || text.empty() || text.size() > CandidateLimit || !Consistent(tm)) return;
    if (selection_) {
        tm->cursor = start_ + length_;
        ClearSelection(tm, tm->cursor);
        tm->romaji_commit_extra = 0;
        tm->romaji_pending = length_;
        selection_ = false;
    }
    applied_ = Replace(tm, text);
    if (!applied_) { // 読みは入っていたので入る
        Replace(tm, Reading());
        Track(tm, composed_reading_);
    }
    state_ = State::Chosen;
}
void Conversion::Refresh(const TextManager *tm) {
    if (state_ != State::Idle && !Consistent(tm)) state_ = State::Idle;
}
Conversion::Typed Conversion::Before(TextManager *tm, char16_t ch, Key key) {
    Typed typed;
    if (!Sane(tm)) return typed;
    // 字 1〜3 は濁点・半濁点・小書き。直前の字を替えるだけで、選択範囲を消さない。
    const bool mark = ch >= 1 && ch <= 3;
    const bool compose = key.compose && key.kana && ch != u' ' && ch != u'\u3000' && ch != u'\n' && !(mark && Selecting(tm));
    // ゲームは確定の時に末尾の n を「ん」にする。未確定のまま続けるので、同じ事を先に済ませる。
    if (compose && tm->romaji_pending > 0 && (tm->buffer[tm->cursor - 1] == u'n' || tm->buffer[tm->cursor - 1] == u'N')) {
        const int pending = tm->romaji_pending, position = tm->cursor - 1;
        calls_.remove(tm, position, 1);
        const bool inserted = calls_.insert(tm, key.katakana ? u'ン' : u'ん', position) != 0;
        tm->romaji_pending = pending - !inserted;
    }
    typed.valid = true;
    typed.length = tm->length;
    typed.cursor = tm->cursor;
    typed.pending = tm->romaji_pending;
    typed.anchor = Anchor(tm);
    typed.selecting = Selecting(tm);
    typed.previous = tm->cursor > 0 ? static_cast<char16_t>(tm->buffer[tm->cursor - 1]) : u'\0';
    // Enter はゲームが確定するので、そのまま通す。
    typed.session = state_ != State::Idle && tm == owner_ && ch != u'\n';
    // 候補を入れた後に打った字は、その候補を確定してから入れる。
    if (typed.session && state_ == State::Chosen && applied_ && Consistent(tm)) tm->romaji_pending = 0;
    if (!key.kana && key.romaji && Composed(tm)) tm->romaji_pending = 0;
    typed.compose = compose;
    if (typed.compose) {
        // 元の処理はかなを打つと先に未確定を確定するので、いったん 0 にして、後で足した分ごと戻す。
        typed.replacing = typed.selecting && typed.anchor != tm->cursor;
        typed.keep = typed.replacing ? 0 : tm->romaji_pending;
        tm->romaji_pending = 0;
    }
    typed.passed = tm->romaji_pending;
    return typed;
}
void Conversion::After(TextManager *tm, const Typed &before, bool entered) {
    if (!before.valid || !Sane(tm)) return;
    if (before.compose) {
        // 濁点のキーは直前の字を置き換えるので、字数は増えない。
        const int pending = before.replacing ? int(entered) : before.keep + tm->length - before.length;
        tm->romaji_commit_extra = 0;
        tm->romaji_pending = std::clamp(pending, 0, tm->cursor);
    }
    const char16_t previous = tm->cursor > 0 ? static_cast<char16_t>(tm->buffer[tm->cursor - 1]) : u'\0';
    const bool same = tm->length == before.length && tm->cursor == before.cursor && previous == before.previous &&
                      Selecting(tm) == before.selecting && Anchor(tm) == before.anchor;
    // 字数の上限などで入らなかった時は、未確定の字と変換を元のまま続ける。
    // 未確定の字数だけが変わったのは、確定であって「入らなかった」ではない。
    if (same && (before.compose || tm->romaji_pending == before.passed)) {
        tm->romaji_pending = before.pending;
        return;
    }
    if (before.session) state_ = State::Idle;
    Track(tm, before.compose);
}
bool Conversion::Backspace(TextManager *tm) {
    if (state_ == State::Idle || !Consistent(tm)) return false;
    const bool revert = state_ == State::Chosen && applied_;
    if (revert) {
        Replace(tm, Reading());
        Track(tm, composed_reading_);
        applied_ = false;
        reverted_ = true;
    }
    state_ = State::Idle;
    return revert;
}
} // namespace gohan::game::chat
