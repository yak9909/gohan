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
    assert(!s.Valid() && !s.Commit(42, before));
    s.Abort(); assert(!s.Commit(42, before)); s.Clear(); assert(!s.Busy());

    assert(OwnNotification(true, true, 0xABC, 1, 0xABC, 1));
    assert(!OwnNotification(false, true, 0xABC, 1, 0xABC, 1));
    assert(!OwnNotification(true, false, 0xABC, 1, 0xABC, 1));
    assert(!OwnNotification(true, true, 0xABC, 0, 0xABC, 1));
    assert(!OwnNotification(true, true, 0xABD, 1, 0xABC, 1));
    assert(MayNeutralize(true, Kind) && !MayNeutralize(false, Kind) && !MayNeutralize(true, 1));

    // 旧形式の欄と生値の分離を純正の読み出し規則で確認する。
    constexpr SavedAddress legacy{0x550001ABCDEF23ULL, 0xA1, 0xBB};
    static_assert(Present(legacy) && SavedValue(legacy) == 0xBB01ABCDEF23ULL);
    static_assert(SavedValue({0x0100000000ULL, 1, 0}) == 0x0100000000ULL);
    static_assert(!Present({0, 1, 0}));
    SavedAddress encoded{};
    const SavedAddress unset{0, 0x80, 0x3A};
    assert(!PrepareSave(unset, 0, encoded) && !PrepareSave(unset, Maximum + 1, encoded));
    assert(PrepareSave(unset, 0x0001ABCDEF23ULL, encoded) && Present(encoded) &&
           SavedValue(encoded) == 0x0001ABCDEF23ULL && encoded.flags == 0x81);
    assert(PrepareSave(legacy, SavedValue(legacy), encoded) && encoded == legacy);
    // 全ての上位4桁、下位0と非0、先頭ゼロ、英字、最大値を同じ純正読み出しで往復する。
    for (unsigned hi = 0; hi <= 0xFFFF; ++hi) {
        for (std::uint64_t low : {0ULL, 0xABCDEF23ULL}) {
            const std::uint64_t wanted = (std::uint64_t(hi) << 32) | low;
            if (!wanted) continue;
            assert(PrepareSave(unset, wanted, encoded) && Present(encoded) &&
                   SavedValue(encoded) == wanted && encoded.flags == 0x81);
            // 通常の記録欄はこの10バイト。保存されたバイト列から読み直す代役。
            std::array<std::uint8_t, 10> bytes{};
            for (unsigned i = 0; i < 8; ++i) bytes[i] = (encoded.raw >> (i * 8)) & 0xFFu;
            bytes[8] = encoded.flags; bytes[9] = encoded.legacy;
            SavedAddress reloaded{0, bytes[8], bytes[9]};
            for (unsigned i = 0; i < 8; ++i) reloaded.raw |= std::uint64_t(bytes[i]) << (i * 8);
            assert(reloaded == encoded);
            const auto seed = Encode(Initial(SavedValue(reloaded), Present(reloaded)));
            assert(Decode(seed, parsed) && parsed == wanted);
            // 連続編集しても同じ値は書き直さず、変更された値は描画キャッシュを通さない。
            SavedAddress next{};
            assert(PrepareSave(encoded, wanted, next) && next == encoded);
            assert(DisplayCurrent(true, encoded, next, 0, 0));
            const auto changedNumber = wanted == Maximum ? wanted - 1 : wanted + 1;
            assert(PrepareSave(encoded, changedNumber, next));
            assert(!DisplayCurrent(true, encoded, next, 0, 0) && SavedValue(next) == changedNumber);
            assert(!DisplayCurrent(true, next, next, 0, 1));
        }
    }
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
