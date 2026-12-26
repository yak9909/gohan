#pragma once
#include <string>
#include <string_view>

// ゲームの文の書き方（ふりがなと色の印）を作る。
//   {漢字|かんじ} … ふりがな    <2>言葉</> … 色。番号はゲームの色の表の物
// ゲームの確認の窓は、大事な言葉や数に 2（青）、「＊」で始まる注意書きに 1（桃）を使う。
namespace gohan::game {
inline std::u16string ScriptText(std::u16string_view source) {
    constexpr char16_t Tag = 0x0E;
    enum : char16_t { Ruby = 0, Colour = 3, Usual = 0xFFFF };
    std::u16string out;
    const auto colour = [&out](char16_t number) { out += {Tag, 0, Colour, 2, number}; };
    for (std::size_t i = 0; i < source.size(); ++i) {
        const auto rest = source.substr(i);
        if (rest.starts_with(u"</>")) { colour(Usual); i += 2; continue; }
        if (rest.size() > 2 && rest[0] == u'<' && rest[1] >= u'0' && rest[1] <= u'9' && rest[2] == u'>') { colour(char16_t(rest[1] - u'0')); i += 2; continue; }
        const auto bar = rest.find(u'|'), end = rest.find(u'}');
        if (rest[0] != u'{' || bar == rest.npos || end == rest.npos || bar > end) { out += rest[0]; continue; }
        const auto base = rest.substr(1, bar - 1), ruby = rest.substr(bar + 1, end - bar - 1);
        out += {Tag, 0, Ruby, char16_t(4 + 2 * ruby.size()), char16_t(2 * base.size()), char16_t(2 * ruby.size())};
        out += ruby;
        out += base;
        i += end;
    }
    return out;
}
} // namespace gohan::game
