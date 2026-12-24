#include "game/player_switch.hpp"
#ifdef GOHAN_DEV
#include "core/utf.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <array>
#include <cstring>

namespace gohan::game::player_switch {
namespace {
using Address = std::uintptr_t;
constexpr Address ResidentSave = 0x002FB920, SetPlayer = 0x005C2D54, MoveToHouse = 0x005B5034, RoomData = 0x00308110;
constexpr Address TidyBeforeSave = 0x005C9BAC; // 通常セーブの時に、今のプレイヤーへ行う片付け
constexpr Address DropFriends = 0x001E5D38, BeginFriends = 0x00608864, EndFriends = 0x00609054, StartThread = 0x003046C0, FriendsSum = 0x0071C8E0;
constexpr Address SaveBusy = 0x006070CC;
constexpr Address FriendsJob = 0x00AF1850, FriendsBuffer = 0x0097C030, FriendsReadyFlag = 0x0097C02C, SaveIds = 0x00AA7990;
constexpr unsigned JobState = 44, JobEnded = 48, FriendsBytes = 169480;
constexpr unsigned Identity = 21926, NameBytes = 18, TownId = 22, SessionFlags = 0x570A; // SessionFlags の bit1 は、始めた時に立ち、通常セーブで消える
constexpr CodeCheck Checks[] = {{ResidentSave, 16, 0x4DA9D905}, {SetPlayer, 16, 0xB42A114A}, {MoveToHouse, 16, 0x2599376F}, {TidyBeforeSave, 16, 0x080762B9},
                                {DropFriends, 16, 0xC7FDF3B9}, {BeginFriends, 16, 0xB5B5F894}, {EndFriends, 16, 0x830863C4}, {StartThread, 16, 0x39DF2966},
                                {FriendsSum, 16, 0x4F06B5A9}, {SaveBusy, 16, 0xD1170770}};
bool ready = false;
// 起動の時に読み込みを進める物の代役。段の一覧が空なので、ゲームは次の段へ移ろうとしない。
alignas(8) std::array<std::uint32_t, 16> loader{};

template <class T> T At(Address address) { return *reinterpret_cast<const T *>(address); }
std::uint8_t *Save(unsigned index) { return reinterpret_cast<std::uint8_t *(*)(unsigned)>(ResidentSave)(index); }
bool Lives(const std::uint8_t *save) {
    if (!save || !memory::Readable(Address(save) + Identity, TownId + 2)) return false;
    return At<std::uint16_t>(Address(save) + Identity) && At<std::uint16_t>(Address(save) + Identity + TownId);
}
struct Native {
    static bool Read(switch_watch::Sample &out) { return switch_watch::Read(out); }
    static bool Saving() { return reinterpret_cast<int (*)()>(SaveBusy)() != 0; }
    static std::uint32_t Loader() { return At<std::uint32_t>(FriendsJob + JobState); }
    static bool LoadEnded() { return At<std::uint8_t>(FriendsJob + JobEnded) != 0; }
    static bool FriendsReady() { return At<std::uint8_t>(FriendsReadyFlag) != 0; }
    static bool FriendsChanged() { // 先頭の 4 バイトは、読んだ時の中身の検査値
        const auto buffer = At<std::uint32_t>(FriendsBuffer);
        if (!memory::Readable(buffer, FriendsBytes)) return true;
        return reinterpret_cast<std::uint32_t (*)(std::uint32_t)>(FriendsSum)(buffer) != At<std::uint32_t>(buffer);
    }
    static unsigned Current() { return At<std::uint8_t>(SaveIds); }
    static bool Exists(unsigned index) { return Lives(Save(index)); }
    static bool Move(unsigned index) {
        auto *room = reinterpret_cast<void *(*)()>(RoomData)();
        return reinterpret_cast<int (*)(void *, unsigned, int, int, int, int)>(MoveToHouse)(room, index, 1, 0, 1, 1) != 0;
    }
    static void Swap(unsigned index) {
        reinterpret_cast<void (*)()>(TidyBeforeSave)(); // 前の人は、ここで通常セーブをした時と同じ形にする
        reinterpret_cast<int (*)()>(DropFriends)();
        reinterpret_cast<void (*)(unsigned, unsigned, const void *)>(SetPlayer)(0, index, nullptr);
        if (auto *save = Save(index)) save[SessionFlags] |= 2;
        loader = {};
        reinterpret_cast<int (*)(void *)>(BeginFriends)(loader.data());
    }
    static void StartLoad() { reinterpret_cast<int (*)(Address)>(StartThread)(FriendsJob); }
    static void FinishLoad() { reinterpret_cast<int (*)(void *)>(EndFriends)(loader.data()); }
};
Machine<Native> machine;
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
Resident Read(unsigned index) {
    Resident out;
    const auto *save = ready && index < Residents ? Save(index) : nullptr;
    if (!Lives(save)) return out;
    out.exists = true;
    out.current = index == Native::Current();
    char16_t name[NameBytes / 2 + 1]{};
    std::memcpy(name, save + Identity + 2, NameBytes);
    char text[64];
    core::ToUtf8(std::u16string_view(name), text, sizeof(text));
    out.name = text;
    return out;
}
Reason Request(unsigned index) { return ready ? machine.Request(index) : Reason::Refused; }
Event Step() { return ready ? machine.Step() : Event::None; }
Reason Why() { return machine.Why(); }
Stage At() { return machine.At(); }
} // namespace gohan::game::player_switch
#endif
