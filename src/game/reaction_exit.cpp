#include "game/reaction_exit.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <3ds.h>

namespace gohan::game::reaction_exit {
namespace {
using Address = std::uintptr_t;
constexpr Address Manager = 0x00949D4C, Lifetime = 0x0094A01C;
constexpr Address Scene = 0x0094A3D8, Save = 0x00AA914C, Slot = 0x00AA7990;
constexpr unsigned PlayerId = 21926, TownId = PlayerId + 22;
constexpr Address Table = 0x008E926C, Wait = 0x0025D798;
constexpr unsigned ManagerBook = 0x1F0, Setup = 32296, Special = 32277, Closing = 32272;
constexpr CodeCheck checks[] = {
    {0x0025F110, 32, 0x742CF359}, {Wait, 32, 0x4D140F76},
    {0x0025D4D4, 64, 0x3E04BC53}, {0x0025F4B8, 32, 0xD7BF706C},
    {0x0025E5FC, 32, 0x9269D185}, {Table, 32, 0x5BFB6B38},
    {0x0025D85C, 64, 0x79DFA0BF}, {0x0025D51C, 40, 0x8B4A1981},
    {0x0025F620, 40, 0xAA93EB70}, {0x0025F0A4, 24, 0x3DD9FBDF},
    {0x0025E3C0, 48, 0xCECDFA43},
};

template<class T> T Read(Address address) { return *reinterpret_cast<const T *>(address); }

bool WritableByte(Address address) {
    MemInfo mem{};
    PageInfo page{};
    return svcQueryMemory(&mem, &page, address) >= 0 && mem.state != MEMSTATE_FREE &&
        (mem.perm & (MEMPERM_READ | MEMPERM_WRITE)) == (MEMPERM_READ | MEMPERM_WRITE) &&
        address >= mem.base_addr && address - mem.base_addr < mem.size;
}
detail::Identity Owner() {
    detail::Identity who;
    if (!NativeHookBackend().supported() || !memory::Readable(Scene, 4) ||
        !memory::Readable(Save, 4) || !memory::Readable(Slot, 1)) return who;
    who.scene = Read<Address>(Scene);
    who.save = Read<Address>(Save);
    who.slot = Read<std::uint8_t>(Slot);
    if (memory::IsHeapPointer(who.save) && memory::Readable(who.save + PlayerId, TownId - PlayerId + 2)) {
        who.player = Read<std::uint16_t>(who.save + PlayerId);
        who.town = Read<std::uint16_t>(who.save + TownId);
    }
    return who;
}
detail::Observation Observe() {
    detail::Observation s;
    if (!NativeHookBackend().supported() || !memory::Readable(Manager, 4) || !memory::Readable(Lifetime, 4)) return s;
    const auto manager = Read<Address>(Manager);
    s.liveBook = Read<Address>(Lifetime);
    if (manager && (!memory::IsHeapPointer(manager) || !memory::Readable(manager + ManagerBook, 4))) return s;
    s.managerBook = manager ? Read<Address>(manager + ManagerBook) : 0;
    s.readable = true;
    if (!s.managerBook || s.managerBook != s.liveBook) return s;
    const auto book = s.managerBook;
    if (!memory::IsHeapPointer(book) || !memory::Readable(book, Setup + 4)) return s;
    s.stock = Read<Address>(book) == Table;
    if (!s.stock) return s;
    s.normal = Read<std::uint8_t>(book + Special) == 0;
    s.ready = Read<unsigned>(book + Setup) >= 4;
    s.waiting = Read<Address>(book + 52) == Wait && !Read<unsigned>(book + 56);
    s.closing = Read<std::uint8_t>(book + Closing) != 0;
    return s;
}
}
bool SameOwner(const Session &session) { return session.Same(Owner()); }
State Close(Session &session) {
    const auto s = Observe();
    if (!session.Track(Owner(), s)) return State::Unsupported;
    switch (detail::Decide(s)) {
    case detail::Action::Clear: return State::Clear;
    case detail::Action::Wait: return State::Waiting;
    case detail::Action::Reject: return State::Unsupported;
    case detail::Action::CloseBook: break;
    }
    // フレーム内ではゲーム停止を呼ばない。自分の拡張フックがあっても元の語で照合する。
    if (!VerifyCode(NativeHookBackend(), checks) || !WritableByte(s.managerBook + Closing)) return State::Unsupported;
    // 照合後も同じ帳でない限り別の画面には書かない。
    const auto again = Observe();
    if (!session.Track(Owner(), again)) return State::Unsupported;
    if (again.managerBook != s.managerBook || detail::Decide(again) != detail::Action::CloseBook) return State::Waiting;
    // 共通の終了要求 0x20 や登録欄は触らない。純正 Wait がドラッグ取消と退場を開始する。
    *reinterpret_cast<std::uint8_t *>(s.managerBook + Closing) = 1;
    return State::Waiting;
}
} // namespace gohan::game::reaction_exit