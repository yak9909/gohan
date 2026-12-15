#pragma once
// チャットコマンドの構文と暦。ゲームに依らない（PC で試験する）。規則は旧版と同じ。
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gohan::features::chat {
enum class Kind { None, Error, List, ItemId, ItemName, Weather, Style, TimeMenu, Time };
enum class TimeOp { Set, Add, Sub };
enum class TimePart { Minutes, Clock, Date, Named };
struct Command {
    Kind kind = Kind::None;
    std::uint16_t item = 0;
    int weather = 0; // 「天気」の項目の選択肢の番号（晴れ 1・くもり 3・雨 5）
    TimeOp op = TimeOp::Set;
    TimePart part = TimePart::Minutes;
    int a = 0, b = 0, c = 0;
    bool has_year = false;
    char query[100] = {};
};
// ゲームの日時と同じ並び（曜日は 0 が日曜）。
struct Date {
    std::int32_t year = 0;
    std::uint8_t month = 0, day = 0, weekday = 0, hour = 0, minute = 0, second = 0;
    std::uint16_t millis = 0;
};
inline constexpr int FirstYear = 2012, LastYear = 2050;

namespace detail {
inline bool Number(const char *s, std::size_t n, int &out) {
    if (!n || n > 4) return false;
    out = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        out = out * 10 + s[i] - '0';
    }
    return true;
}
// 数字 1 つは分、`HH:mm` は時刻、`-` か `/` の区切りは日付（年は省ける）。
inline bool TimeValue(const char *s, Command &out) {
    const std::size_t n = std::strlen(s);
    const char *colon = std::strchr(s, ':');
    if (colon) {
        out.part = TimePart::Clock;
        return !std::strchr(colon + 1, ':') && Number(s, colon - s, out.a) && Number(colon + 1, n - (colon - s) - 1, out.b);
    }
    const char *first = std::strpbrk(s, "-/");
    if (!first) { out.part = TimePart::Minutes; return Number(s, n, out.a); }
    const char *last = std::strpbrk(first + 1, "-/");
    out.part = TimePart::Date;
    out.has_year = last != nullptr;
    if (!last) return Number(s, first - s, out.b) && Number(first + 1, n - (first - s) - 1, out.c);
    return !std::strpbrk(last + 1, "-/") && Number(s, first - s, out.a) &&
           Number(first + 1, last - first - 1, out.b) && Number(last + 1, n - (last - s) - 1, out.c);
}
} // namespace detail

// 振り分け: コマンド名に完全一致 → 数字か a〜f・A〜F で始まれば ID → 先頭が 0x80 以上ならかなの名前。
// それ以外（普通の英字の会話）は None で、普通に送る。
inline Command Parse(const char *text) {
    Command out;
    if (!text || !*text) return out;
    if (!std::strcmp(text, "list")) { out.kind = Kind::List; return out; }
    if (!std::strcmp(text, "hair") || !std::strcmp(text, "style") || !std::strcmp(text, "eye") || !std::strcmp(text, "eyes")) {
        out.kind = Kind::Style; return out;
    }
    if (!std::strncmp(text, "weather", 7) && (!text[7] || text[7] == ' ')) {
        out.kind = Kind::Error;
        if (!std::strcmp(text, "weather clear")) { out.kind = Kind::Weather; out.weather = 1; }
        if (!std::strcmp(text, "weather cloudy")) { out.kind = Kind::Weather; out.weather = 3; }
        if (!std::strcmp(text, "weather rain")) { out.kind = Kind::Weather; out.weather = 5; }
        return out;
    }
    if (!std::strncmp(text, "time", 4) && (!text[4] || text[4] == ' ')) {
        out.kind = Kind::Error;
        if (!std::strcmp(text, "time set")) { out.kind = Kind::TimeMenu; return out; }
        const char *value = nullptr;
        if (!std::strncmp(text, "time set ", 9)) { out.op = TimeOp::Set; value = text + 9; }
        if (!std::strncmp(text, "time add ", 9)) { out.op = TimeOp::Add; value = text + 9; }
        if (!std::strncmp(text, "time sub ", 9)) { out.op = TimeOp::Sub; value = text + 9; }
        if (!value) return out;
        if (out.op == TimeOp::Set) {
            const char *names[] = {"day", "night", "noon", "midnight"};
            const int hours[] = {7, 18, 12, 0};
            for (std::size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
                if (!std::strcmp(value, names[i])) { out.kind = Kind::Time; out.part = TimePart::Named; out.a = hours[i]; return out; }
        }
        if (detail::TimeValue(value, out)) out.kind = Kind::Time;
        return out;
    }
    const char c = text[0];
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
        out.kind = Kind::Error;
        const char *digits = text;
        if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) digits += 2;
        const std::size_t n = std::strlen(digits);
        if (!n || n > 4) return out;
        std::uint32_t id = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const char x = digits[i];
            const int d = x >= '0' && x <= '9' ? x - '0' : x >= 'a' && x <= 'f' ? x - 'a' + 10 : x >= 'A' && x <= 'F' ? x - 'A' + 10 : -1;
            if (d < 0) return out;
            id = id * 16 + static_cast<unsigned>(d);
        }
        if (id < 0x7FFE) { out.kind = Kind::ItemId; out.item = static_cast<std::uint16_t>(id); }
        return out;
    }
    if (static_cast<unsigned char>(c) >= 0x80) {
        out.kind = Kind::ItemName;
        std::strncpy(out.query, text, sizeof(out.query) - 1);
    }
    return out;
}

inline bool Leap(int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
inline int Days(int y, int m) {
    const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m >= 1 && m <= 12 ? days[m - 1] + (m == 2 && Leap(y) ? 1 : 0) : 0;
}
inline bool Valid(const Date &d) {
    return d.year >= FirstYear && d.year <= LastYear && d.month >= 1 && d.month <= 12 && d.day >= 1 &&
           d.day <= Days(d.year, d.month) && d.hour < 24 && d.minute < 60 && d.second < 60 && d.millis < 1000;
}
// 2012-01-01 からの日数。
inline int Ordinal(const Date &d) {
    int day = 0;
    for (int y = FirstYear; y < d.year; ++y) day += Leap(y) ? 366 : 365;
    for (int m = 1; m < d.month; ++m) day += Days(d.year, m);
    return day + d.day - 1;
}
inline bool FromOrdinal(int value, Date &d) {
    if (value < 0) return false;
    int y = FirstYear, m = 1;
    while (y <= LastYear && value >= (Leap(y) ? 366 : 365)) { value -= Leap(y) ? 366 : 365; ++y; }
    if (y > LastYear) return false;
    while (value >= Days(y, m)) { value -= Days(y, m); ++m; }
    d.year = y; d.month = static_cast<std::uint8_t>(m); d.day = static_cast<std::uint8_t>(value + 1);
    return true;
}
// 今の日時に命令を当てた結果。範囲外（2012〜2050 年の外・壊れた日時）は false。
inline bool ApplyTime(const Command &cmd, const Date &current, Date &out) {
    if (cmd.kind != Kind::Time || !Valid(current)) return false;
    out = current;
    if (cmd.op == TimeOp::Set) {
        if (cmd.part == TimePart::Minutes) {
            if (cmd.a >= 60) return false;
            out.minute = static_cast<std::uint8_t>(cmd.a); out.second = 0; out.millis = 0;
        } else if (cmd.part == TimePart::Clock || cmd.part == TimePart::Named) {
            if (cmd.a >= 24 || cmd.b >= 60) return false;
            out.hour = static_cast<std::uint8_t>(cmd.a); out.minute = static_cast<std::uint8_t>(cmd.b); out.second = 0; out.millis = 0;
        } else {
            if (cmd.b < 1 || cmd.b > 12 || cmd.c < 1 || cmd.c > 31) return false;
            if (cmd.has_year) out.year = cmd.a;
            out.month = static_cast<std::uint8_t>(cmd.b); out.day = static_cast<std::uint8_t>(cmd.c);
        }
    } else {
        const int sign = cmd.op == TimeOp::Add ? 1 : -1;
        std::int64_t delta = 0;
        if (cmd.part == TimePart::Date) {
            // 月の加減算は暦で数え、月末は移る先の最終日へ丸める（30 日固定にはしない）。
            const std::int64_t months = static_cast<std::int64_t>(out.year) * 12 + out.month - 1 +
                                        sign * (static_cast<std::int64_t>(cmd.a) * 12 + cmd.b);
            if (months < FirstYear * 12 || months >= (LastYear + 1) * 12) return false;
            out.year = static_cast<std::int32_t>(months / 12); out.month = static_cast<std::uint8_t>(months % 12 + 1);
            if (out.day > Days(out.year, out.month)) out.day = static_cast<std::uint8_t>(Days(out.year, out.month));
            delta = static_cast<std::int64_t>(cmd.c) * 24 * 60;
        } else delta = cmd.part == TimePart::Minutes ? cmd.a : static_cast<std::int64_t>(cmd.a) * 60 + cmd.b;
        const std::int64_t minutes = static_cast<std::int64_t>(Ordinal(out)) * 24 * 60 + out.hour * 60 + out.minute + sign * delta;
        if (minutes < 0 || minutes / 1440 > 20000 || !FromOrdinal(static_cast<int>(minutes / 1440), out)) return false;
        out.hour = static_cast<std::uint8_t>(minutes % 1440 / 60); out.minute = static_cast<std::uint8_t>(minutes % 60);
    }
    if (!Valid(out)) return false;
    // 2012-01-01 は日曜。ゲームが使う曜日も日付と合わせる。
    out.weekday = static_cast<std::uint8_t>(Ordinal(out) % 7);
    return true;
}
// 名前の検索の正規化: ひらがな → カタカナ、全角英数 → 半角、英字 → 小文字。UTF-8 の誤りは false。
inline bool NormalizeKana(const char *in, char *out, std::size_t cap) {
    std::size_t n = 0;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(in); *p;) {
        std::uint32_t c = *p++;
        if (c >= 0x80) {
            if (c >= 0xC2 && c < 0xE0) {
                if ((*p & 0xC0) != 0x80) return false;
                c = ((c & 31) << 6) | (*p++ & 63);
            } else if (c >= 0xE0 && c < 0xF0) {
                if (!p[0] || !p[1] || (p[0] & 0xC0) != 0x80 || (p[1] & 0xC0) != 0x80) return false;
                c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2;
            } else return false;
        }
        if (c >= 0x3041 && c <= 0x3096) c += 0x60;
        if (c >= 0xFF01 && c <= 0xFF5E) c -= 0xFEE0;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        const std::size_t bytes = c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
        if (n + bytes >= cap) return false;
        if (bytes == 1) out[n++] = static_cast<char>(c);
        else if (bytes == 2) { out[n++] = static_cast<char>(0xC0 | (c >> 6)); out[n++] = static_cast<char>(0x80 | (c & 63)); }
        else {
            out[n++] = static_cast<char>(0xE0 | (c >> 12)); out[n++] = static_cast<char>(0x80 | ((c >> 6) & 63));
            out[n++] = static_cast<char>(0x80 | (c & 63));
        }
    }
    out[n] = 0;
    return true;
}
} // namespace gohan::features::chat
