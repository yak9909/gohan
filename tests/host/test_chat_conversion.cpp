// 入力欄の変換の区切り（game/chat_conversion）。ゲームの字の挿入・削除は同じ決まりの代役で受ける。
#include "game/chat_conversion.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace gohan::game;
using chat::Conversion;
using generated::TextManager;

namespace {
bool Valid(const void *p) { return p != nullptr; }
void Remove(TextManager *tm, int position, int count) {
    const int first = tm->cursor - tm->romaji_pending;
    const int overlap = std::max(0, std::min(position + count, tm->cursor) - std::max(position, first));
    std::memmove(tm->buffer + position, tm->buffer + position + count, std::size_t(tm->length - position - count) * 2);
    tm->length -= count;
    tm->romaji_pending -= overlap;
    if (tm->cursor > position) tm->cursor = std::max(position, tm->cursor - count);
}
int Insert(TextManager *tm, char16_t ch, int position) {
    if (tm->length - tm->romaji_pending >= tm->max_length || tm->length >= tm->max_length) return 0;
    std::memmove(tm->buffer + position + 1, tm->buffer + position, std::size_t(tm->length - position) * 2);
    tm->buffer[position] = ch;
    ++tm->length;
    ++tm->cursor;
    return 1;
}
void Finish(TextManager *) {}

struct Field {
    std::uint16_t text[80]{};
    TextManager tm{};
    Conversion conversion{{Valid, Remove, Insert, Finish}};
    explicit Field(std::u16string_view value, int pending = 0, int max = 32) {
        std::copy(value.begin(), value.end(), text);
        tm.buffer = text;
        tm.length = tm.cursor = int(value.size());
        tm.max_length = max;
        tm.romaji_pending = pending;
    }
    void Select(int anchor, int cursor) { std::memcpy(tm.unk_1C, &anchor, 4); tm.unk_1C[4] = 1; tm.cursor = cursor; }
    std::u16string Text() const { return {reinterpret_cast<const char16_t *>(text), std::size_t(tm.length)}; }
    // ゲームの字の入力と同じ順。未確定はそのまま残る（ローマ字の入力の途中と同じ）。
    void Type(char16_t ch) {
        const auto before = conversion.Before(&tm, ch);
        if (ch == u'\n') tm.romaji_pending = 0;
        else if (Insert(&tm, ch, tm.cursor)) ++tm.romaji_pending;
        conversion.After(&tm, before);
    }
};
using State = Conversion::State;

void Pending() {
    Field f(u"あかんじ", 3);
    const auto key = f.conversion.TargetKey(&f.tm);
    assert(key && f.conversion.Begin(&f.tm) == Conversion::Start::Ok);
    assert((std::u16string(f.conversion.Reading().begin(), f.conversion.Reading().end()) == u"かんじ"));
    f.conversion.Apply(&f.tm, std::u16string_view(u"漢字"));
    assert(f.Text() == u"あ漢字" && f.tm.romaji_pending == 2 && f.tm.cursor == 3);
    f.conversion.Apply(&f.tm, std::u16string_view(u"感じ取る")); // 選び直し
    assert(f.Text() == u"あ感じ取る" && f.tm.romaji_pending == 4);
    f.conversion.Refresh(&f.tm);
    assert(f.conversion.Current() == State::Chosen);
    assert(f.conversion.Backspace(&f.tm)); // 読みへ戻る
    assert(f.Text() == u"あかんじ" && f.tm.romaji_pending == 3 && f.conversion.TargetKey(&f.tm) == key);
    assert(f.conversion.TakeReverted() && !f.conversion.TakeReverted() && f.conversion.Current() == State::Idle);
    assert(!f.conversion.Backspace(&f.tm)); // もう一度はゲームの後退
}
void Confirm() {
    Field f(u"かんじ", 3);
    f.conversion.Begin(&f.tm);
    f.conversion.Apply(&f.tm, std::u16string_view(u"漢字"));
    f.Type(u'\n');
    assert(f.tm.romaji_pending == 0 && f.Text() == u"漢字"); // Enter の確定は「入らなかった」とみなさない
    f.conversion.Refresh(&f.tm);
    assert(f.conversion.Current() == State::Idle && !f.conversion.TargetKey(&f.tm));
    // 次の字を打つと、入れた候補を確定してから入る。
    Field g(u"かんじ", 3);
    g.conversion.Begin(&g.tm);
    g.conversion.Apply(&g.tm, std::u16string_view(u"漢字"));
    g.Type(u'を');
    assert(g.Text() == u"漢字を" && g.tm.romaji_pending == 1 && g.conversion.Current() == State::Idle);
}
void Full() {
    // 字数の上限で入らない候補は、読みへ戻す。
    Field f(u"ああかん", 2, 4);
    f.conversion.Begin(&f.tm);
    f.conversion.Apply(&f.tm, std::u16string_view(u"看板屋"));
    assert(f.Text() == u"ああかん" && f.tm.romaji_pending == 2 && !f.conversion.Applied());
    f.conversion.Apply(&f.tm, std::u16string_view(u"看板")); // 続けて入る候補を選べる
    assert(f.Text() == u"ああ看板" && f.conversion.Applied());
    // 上限で入らなかった字は、未確定の候補も変換も終わらせない。
    f.Type(u'を');
    assert(f.Text() == u"ああ看板" && f.tm.romaji_pending == 2 && f.conversion.Current() == State::Chosen);
}
void Selection() {
    Field f(u"きょうは");
    assert(!f.conversion.TargetKey(&f.tm) && f.conversion.Begin(&f.tm) == Conversion::Start::NoTarget);
    f.Select(3, 0); // 後ろから前へ選んでも同じ
    assert(f.conversion.TargetKey(&f.tm) && f.conversion.Begin(&f.tm) == Conversion::Start::Ok);
    assert(f.tm.unk_1C[4] == 1 && f.tm.romaji_pending == 0); // 選ぶまでは選択のまま
    f.conversion.Apply(&f.tm, std::u16string_view(u"今日"));
    assert(f.Text() == u"今日は" && f.tm.unk_1C[4] == 0 && f.tm.romaji_pending == 2 && f.tm.cursor == 2);
}
void Guards() {
    Field f(u"かんじ", 3);
    f.conversion.Begin(&f.tm);
    f.tm.cursor = 1; f.tm.romaji_pending = 0; // カーソルが動いて確定した
    f.conversion.Apply(&f.tm, std::u16string_view(u"漢字"));
    assert(f.Text() == u"かんじ");
    f.conversion.Refresh(&f.tm);
    assert(f.conversion.Current() == State::Idle);
    f.tm.cursor = 9; // 壊れた値
    assert(!f.conversion.TargetKey(&f.tm) && f.conversion.Begin(&f.tm) == Conversion::Start::NoField);
    assert(!f.conversion.TargetKey(nullptr) && f.conversion.Begin(nullptr) == Conversion::Start::NoField);
    Field g(std::u16string(33, u'あ'), 33, 40);
    assert(!g.conversion.TargetKey(&g.tm) && g.conversion.Begin(&g.tm) == Conversion::Start::TooLong);
}
} // namespace
int main() {
    Pending(); Confirm(); Full(); Selection(); Guards();
    std::puts("chat conversion: OK");
}
