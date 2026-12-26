// ふりがなと色の印が、ゲームの文と同じ並びになる。
#include "game/script_text.hpp"
#include <cassert>
#include <cstdio>

using gohan::game::ScriptText;
int main() {
    // ゲームの文「保存しないで」（ほぞん）と、色 2 の始まりと終わり
    assert(ScriptText(u"{保存|ほぞん}しないで") == (std::u16string{0x0E, 0, 0, 10, 4, 6} + u"ほぞん保存しないで"));
    assert(ScriptText(u"1日<2>5個</>まで") == (std::u16string(u"1日") + std::u16string{0x0E, 0, 3, 2, 2} + u"5個" + std::u16string{0x0E, 0, 3, 2, 0xFFFF} + u"まで"));
    assert(ScriptText(u"<2>{海|うみ}の</>\n") == (std::u16string{0x0E, 0, 3, 2, 2, 0x0E, 0, 0, 8, 2, 4} + u"うみ海の" + std::u16string{0x0E, 0, 3, 2, 0xFFFF} + u"\n"));
    assert(ScriptText(u"a<b>{c}|<") == u"a<b>{c}|<" && ScriptText(u"").empty()); // 印でない物は、そのまま
    std::puts("script_text OK");
}
