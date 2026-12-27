#include "game/card_dream.hpp"
#include "game/script_text.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::card::dream;

int main() {
    static_assert(Kind == 10 && DigitCount == 12 && Maximum == 0xFFFFFFFFFFFFULL);
    static_assert(Initial(0xA123, true).digits == DigitCount && Initial(Maximum, true).value == Maximum);
    static_assert(!Initial(Maximum + 1, true).digits && !Initial(0, false).digits);
    constexpr auto example = Encode(Initial(0x0001ABCDEF23ULL, true));
    static_assert(example[0] == '0' && example[3] == '1' && example[4] == 'A' && example[9] == 'F' &&
                  example[10] == '2' && example[11] == '3' && !example[12]);
    std::uint64_t parsed = 0;
    assert(Decode(example, parsed) && parsed == 0x0001ABCDEF23ULL);
    assert(Decode(Encode(Initial(Maximum, true)), parsed) && parsed == Maximum);
    assert(Decode(Encode(Initial(0, true)), parsed) && parsed == 0);
    assert(!Decode(Encode(Initial(0, false)), parsed));
    auto text = example; text[4] = 'a';
    assert(Decode(text, parsed) && parsed == 0x0001ABCDEF23ULL);
    text[1] = '-'; assert(!Decode(text, parsed));
    text = example; text[7] = 'G'; assert(!Decode(text, parsed));
    text = example; text[12] = '9'; assert(!Decode(text, parsed));
    text = example; text[0] = 0xFF11; assert(!Decode(text, parsed));

    const SavedAddress before{0x1234, 1, 0}, changed{0x1235, 1, 0};
    InputSession s;
    assert(s.Begin(42, before, Initial(0x1234, true)) && s.Busy());
    assert(!s.Begin(42, before, {}) && !s.Attach(0));
    assert(s.Attach(77) && s.Attach(77) && !s.Attach(78) && !s.End(78, 1, 0xABCDEF));
    assert(s.End(77, 1, 0xABCDEF) && s.Valid() && s.Number() == 0xABCDEF);
    assert(s.Commit(42, before) && !s.Commit(41, before) && !s.Commit(42, changed));
    assert(!s.Commit(42, before, true) && !s.End(77, 1, 3));
    s.Clear();
    assert(s.Begin(42, before, {}) && s.Attach(77) && s.End(77, 0, 0xFFFF));
    assert(s.Valid() && !s.Commit(42, before));
    s.Clear();
    assert(s.Begin(42, before, {}) && s.Attach(77) && s.End(77, 1, Maximum + 1));
    assert(!s.Valid() && !s.Commit(42, before));
    s.Clear();
    assert(s.Begin(42, before, {}) && s.Attach(77) && s.End(77, 1, 0xABC, false));
    assert(!s.Valid() && !s.Commit(42, before));
    s.Clear();
    assert(s.Begin(42, before, {}) && s.Attach(77));
    s.Abort();
    assert(s.Busy() && s.End(77, 1, Maximum) && !s.Commit(42, before));
    s.Clear();
    assert(s.Begin(42, before, {}) && s.Attach(77) && s.End(77, 1, 0));
    assert(s.Commit(42, before) && s.Number() == 0);
    s.Abort(); assert(!s.Commit(42, before)); s.Clear(); assert(!s.Busy());

    assert(OwnNotification(true, true, 0xABC, 1, 0xABC, 1));
    assert(!OwnNotification(false, true, 0xABC, 1, 0xABC, 1));
    assert(!OwnNotification(true, false, 0xABC, 1, 0xABC, 1));
    assert(!OwnNotification(true, true, 0xABC, 0, 0xABC, 1));
    assert(!OwnNotification(true, true, 0xABD, 1, 0xABC, 1));
    assert(MayNeutralize(true, Kind) && !MayNeutralize(false, Kind) && !MayNeutralize(true, 1));

    const auto title = gohan::game::ScriptText(u"{夢番地|ゆめばんち}を　{変更|へんこう}します");
    const std::u16string expected = {0xE, 0, 0, 14, 6, 10, u'ゆ', u'め', u'ば', u'ん', u'ち',
                                    u'夢', u'番', u'地', u'を', u'　', 0xE, 0, 0, 12, 4, 8,
                                    u'へ', u'ん', u'こ', u'う', u'変', u'更', u'し', u'ま', u'す'};
    assert(title == expected);
    RequestShutdown(); Shutdown(); Shutdown();
    RefreshDisplay(); RestoreDisplay();
    assert(!Wire() && !Begin(42) && !CanBegin(42) && !Busy() && Step() == PollResult::Failed);
    std::puts("card dream: ok");
}
