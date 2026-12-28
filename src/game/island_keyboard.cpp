#include "game/island_keyboard.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/bottom_screen.hpp"
#include <array>
#include <cstring>

namespace gohan::game::island_keyboard {
namespace {
using namespace generated;
using Address=std::uintptr_t;
template<class T> T &At(Address a) { return *reinterpret_cast<T *>(a); }
constexpr Address Seed=0x958100, Buffer=0x958108, Ready=0x9580E1, Answer=0xAD0278;
constexpr CodeCheck checks[]={{0x00528C60,32,0x791DA831},{0x0021C24C,32,0x06C7AD0D},{0x0021BF80,32,0xBBFEBA5B}};
alignas(4) std::array<char16_t, 32> text{};
Address child=0;
bool closing=false, seen=false;
unsigned frames=0;
Result result=Result::Waiting;
std::uint32_t number=0;
struct Field { Address address; unsigned size, saved=0; };
Field fields[]={{0xAD0144,4},{0xAD0148,4},{0xAD0158,4},{0xAD0160,2},
    {0xAD0253,1},{0xAD0254,1},{0xAD025A,1},{0xAD025B,1},{0xAD025C,1},
    {0x9580E2,1},{0x9580E3,1},{Seed,4},{Buffer,4},{Ready,1},{Answer,4},{0xAD0260,4}};
void Restore() {
    for (const auto &f:fields) std::memcpy(reinterpret_cast<void *>(f.address),&f.saved,f.size);
    child=0; text.fill(0);
}
}
bool Active() { return child!=0; }
bool Open() {
    const auto parent=At<Address>(g_BsMenuMgr_addr);
    if (!parent || child || At<Address>(g_BsSkb_addr) || !VerifyNative(checks)) return false;
    for (auto &f:fields) std::memcpy(&f.saved,reinterpret_cast<const void *>(f.address),f.size);
    // カタログの検索窓と同じ設定。親の検索辞書には触れず、入力先を専用に持つ。
    text.fill(0); number=frames=0; closing=seen=false; result=Result::Waiting;
    At<unsigned>(0xAD0144)=1; At<unsigned>(0xAD0148)=2; At<unsigned>(0xAD0158)=0;
    At<std::uint16_t>(0xAD0160)=8;
    for (auto a:{0xAD025A,0xAD025B,0xAD025C}) At<std::uint8_t>(a)=1;
    for (auto a:{0xAD0253,0xAD0254,0x9580E2,0x9580E1}) At<std::uint8_t>(a)=0;
    At<std::uint8_t>(0x9580E3)=14;
    At<Address>(Seed)=At<Address>(Buffer)=reinterpret_cast<Address>(text.data());
    child=reinterpret_cast<Address(*)(unsigned,Address,unsigned)>(0x528C60)(574,parent,0);
    if (!child) { Restore(); return false; }
    At<std::uint8_t>(child+4424)=0;
    return true;
}
Result Poll(std::uint32_t &value, bool cancel) {
    if (!child) return Result::Error;
    const auto live=At<Address>(g_BsSkb_addr);
    if (live && live!=child) { child=0; text.fill(0); return Result::Error; }
    if (!live) {
        if (!seen && ++frames<600) return Result::Waiting;
        value=number; number=0; Restore();
        return closing ? result : Result::Error;
    }
    seen=true;
    if (!closing && cancel && !At<std::uint8_t>(Ready)) CloseBottomKeyboard();
    if (!closing && At<std::uint8_t>(Ready)) {
        const auto answer=At<unsigned>(Answer);
        result=!cancel && answer==AcnlKeyboard_Submit ? Result::Submit : Result::Cancel;
        if (result==Result::Submit) number=Parse(text.data());
        closing=true;
        // カタログと同様に子自身の終了要求を呼び、消えるまでバッファを保持。
        reinterpret_cast<void(*)(Address)>(At<Address>(At<Address>(child)+68))(child);
    }
    return Result::Waiting;
}
}
