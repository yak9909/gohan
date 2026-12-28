#pragma once
#include <cstdint>
namespace gohan::game::island_keyboard {
enum class Result { Waiting, Cancel, Submit, Error };
bool Open();
Result Poll(std::uint32_t &value, bool cancel=false);
bool Active();
constexpr std::uint32_t Parse(const char16_t *text) {
    std::uint32_t result=0;
    for (unsigned i=0;i<8;++i) {
        unsigned c=text[i];
        if (c>=0xFF01 && c<=0xFF5E) c-=0xFEE0;
        if (c>='a' && c<='f') c-='a'-'A';
        if (c>='0' && c<='9') result=(result<<4)|(c-'0');
        else if (c>='A' && c<='F') result=(result<<4)|(c-'A'+10);
        else return 0;
    }
    return text[8] ? 0 : result;
}
}
