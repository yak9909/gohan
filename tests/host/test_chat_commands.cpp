// チャットコマンドの構文・暦・かなの正規化（旧版の振る舞いを期待値に）。
#include "features/chat/command_parser.hpp"
#include <cassert>
#include <cstring>
using namespace gohan::features::chat;

namespace {
Date Make(int y, int m, int d, int h = 0, int mi = 0) {
    Date out;
    out.year = y; out.month = static_cast<std::uint8_t>(m); out.day = static_cast<std::uint8_t>(d);
    out.hour = static_cast<std::uint8_t>(h); out.minute = static_cast<std::uint8_t>(mi);
    return out;
}
bool Same(const Date &a, int y, int m, int d, int h, int mi) {
    return a.year == y && a.month == m && a.day == d && a.hour == h && a.minute == mi;
}
} // namespace

int main() {
    // 振り分け。
    assert(Parse("list").kind == Kind::List);
    assert(Parse("").kind == Kind::None && Parse(nullptr).kind == Kind::None);
    assert(Parse("hello").kind == Kind::None && Parse("timex").kind == Kind::None);
    assert(Parse("hair").kind == Kind::Style && Parse("eyes").kind == Kind::Style);
    assert(Parse("weather rain").kind == Kind::Weather && Parse("weather rain").weather == 5);
    assert(Parse("weather clear").weather == 1 && Parse("weather cloudy").weather == 3);
    assert(Parse("weather snow").kind == Kind::Error && Parse("weather").kind == Kind::Error);
    assert(Parse("time").kind == Kind::Error && Parse("time set").kind == Kind::TimeMenu);
    auto c = Parse("time set night");
    assert(c.kind == Kind::Time && c.part == TimePart::Named && c.a == 18);
    c = Parse("time set 30");
    assert(c.kind == Kind::Time && c.part == TimePart::Minutes && c.a == 30);
    c = Parse("time set 12:05");
    assert(c.kind == Kind::Time && c.part == TimePart::Clock && c.a == 12 && c.b == 5);
    c = Parse("time add 2024-1-2");
    assert(c.kind == Kind::Time && c.op == TimeOp::Add && c.part == TimePart::Date && c.has_year && c.a == 2024 && c.b == 1 && c.c == 2);
    c = Parse("time sub 1/31");
    assert(c.kind == Kind::Time && c.op == TimeOp::Sub && !c.has_year && c.b == 1 && c.c == 31);
    assert(Parse("time set 1:2:3").kind == Kind::Error && Parse("time set 12345").kind == Kind::Error);
    assert(Parse("time mul 3").kind == Kind::Error);
    c = Parse("abc");
    assert(c.kind == Kind::ItemId && c.item == 0xABC);
    c = Parse("0x2001");
    assert(c.kind == Kind::ItemId && c.item == 0x2001);
    assert(Parse("7FFE").kind == Kind::Error && Parse("12345").kind == Kind::Error && Parse("0x").kind == Kind::Error);
    assert(Parse("1g").kind == Kind::Error);
    c = Parse("ぴあの");
    assert(c.kind == Kind::ItemName && !std::strcmp(c.query, "ぴあの"));

    // 暦。2012-01-01 は日曜（0）。2024-02-29 は木曜（4）。
    Date out;
    c = Parse("time set 2024-2-29");
    assert(ApplyTime(c, Make(2013, 5, 6, 10, 20), out) && Same(out, 2024, 2, 29, 10, 20) && out.weekday == 4);
    assert(ApplyTime(Parse("time set 2012-1-1"), Make(2013, 5, 6), out) && out.weekday == 0);
    // 存在しない日・範囲外は変えない。
    assert(!ApplyTime(Parse("time set 2023-2-29"), Make(2013, 5, 6), out));
    assert(!ApplyTime(Parse("time set 2051-1-1"), Make(2013, 5, 6), out));
    assert(!ApplyTime(Parse("time set 60"), Make(2013, 5, 6), out));
    assert(!ApplyTime(Parse("time set 24:00"), Make(2013, 5, 6), out));
    // 数字 1 つは分。秒とミリ秒は 0。
    Date now = Make(2013, 5, 6, 10, 20); now.second = 30; now.millis = 500;
    assert(ApplyTime(Parse("time set 45"), now, out) && Same(out, 2013, 5, 6, 10, 45) && out.second == 0 && out.millis == 0);
    assert(ApplyTime(Parse("time set day"), now, out) && Same(out, 2013, 5, 6, 7, 0));
    // 月の加減算は暦で、月末は丸める。閏年。
    assert(ApplyTime(Parse("time add 1/0"), Make(2013, 1, 31, 9), out) && Same(out, 2013, 2, 28, 9, 0));
    assert(ApplyTime(Parse("time add 1/0"), Make(2016, 1, 31), out) && Same(out, 2016, 2, 29, 0, 0));
    assert(ApplyTime(Parse("time add 1-0-0"), Make(2012, 2, 29), out) && Same(out, 2013, 2, 28, 0, 0));
    assert(ApplyTime(Parse("time sub 0/1"), Make(2013, 3, 1, 0, 30), out) && Same(out, 2013, 2, 28, 0, 30));
    // 時刻の加減算は日をまたぐ。
    assert(ApplyTime(Parse("time add 1:45"), Make(2013, 12, 31, 23, 30), out) && Same(out, 2014, 1, 1, 1, 15));
    assert(ApplyTime(Parse("time sub 30"), Make(2013, 1, 1, 0, 10), out) && Same(out, 2012, 12, 31, 23, 40));
    // 範囲の端。
    assert(!ApplyTime(Parse("time add 1"), Make(2050, 12, 31, 23, 59), out));
    assert(!ApplyTime(Parse("time sub 1"), Make(2012, 1, 1, 0, 0), out));
    assert(!ApplyTime(Parse("time sub 1/0"), Make(2012, 1, 15), out));
    // 今の日時が壊れていれば何もしない。
    assert(!ApplyTime(Parse("time set 30"), Make(2013, 13, 1), out));

    // かなの正規化。
    char buf[64];
    assert(NormalizeKana("ぴアノＡb", buf, sizeof(buf)) && !std::strcmp(buf, "ピアノab"));
    assert(NormalizeKana("ＡＢｃ１", buf, sizeof(buf)) && !std::strcmp(buf, "abc1"));
    assert(!NormalizeKana("\xE3\x81", buf, sizeof(buf)));
    assert(!NormalizeKana("ぴあの", buf, 4));
}
