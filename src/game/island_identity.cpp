#include "game/island_identity.hpp"
#include "game/island_identity_model.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "core/signal.hpp"
#include <cstring>
#include <3ds.h>

namespace gohan::game::island_identity {
namespace {
using namespace generated;
using namespace detail;
constexpr Address NetMgr = g_NetGameMgrPtr_addr, Framework = 0x00A1C0B8, SessionManager = 0x0096EA7C;
constexpr Address Scene = 0x0094A3D8, RoomRequest = 0x0094A3D0, NextRoom = 0x0095133B;
constexpr Address Entering = 0x0094A3C9, Fade = 0x0094A3CF, OwnActor = 0x00AA7994, OwnSave = 0x00AA914C;
constexpr Address Mapping = 0x00AA7990, MatchTable = 0x008F9530;
constexpr unsigned Mode = 0x13266, LocalIndex = 0x13268, Registered = 0x1326C, Active = 0x1326E;
constexpr unsigned Connected1 = 0x132AC, Connected2 = 0x132AE;
constexpr unsigned PlayerIdOffset = 0x55A6, VillageIdOffset = PlayerIdOffset + 22;
constexpr CodeCheck checks[] = {
    {Save_GetPlayerByOnlineSlot_addr, 144, 0x1CB69D95}, {0x00305F6C, 16, 0x49F82929},
    {0x0075D7A4, 40, 0x782C43DA}, {0x00186E18, 136, 0x92B31BF6},
    {0x00186D24, 140, 0xF647AC5F}, {0x00617E74, 100, 0xF9EB3FDA},
    {0x00513AB8, 64, 0x5C7E8664}, {0x00513510, 76, 0x5244B376},
    {0x0075E980, 52, 0xDAA523D1}, {0x0075D7CC, 52, 0x81880727},
};
core::Signal wired;
bool Readable(Address address, unsigned n) {
    MemInfo m{};
    PageInfo p{};
    return address >= 0x100000 && n && address < 0x40000000 && n <= 0x40000000 - address &&
        R_SUCCEEDED(svcQueryMemory(&m, &p, address)) && m.state != MEMSTATE_FREE && (m.perm & MEMPERM_READ) &&
        address >= m.base_addr && address - m.base_addr < m.size && n <= m.size - (address - m.base_addr);
}
template<class T> bool Load(Address address, T &out) {
    if (!Readable(address, sizeof(T))) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(T));
    core::AcquireFence();
    return true;
}
template<class T> T At(Address address) { T value{}; Load(address, value); return value; }
bool Object(Address address, unsigned n) { return !(address & 3) && Readable(address, n); }

struct Native {
    Context Current() const {
        Context c{};
        c.room = At<std::uint8_t>(g_CurrentRoomId_addr);
        if (c.room < 0x68 || c.room > 0x7F) return {};
        c.scene = At<Address>(Scene);
        c.actor = At<Address>(OwnActor);
        c.save = At<Address>(OwnSave);
        if (!c.scene || !c.actor || !c.save || At<std::uint16_t>(RoomRequest) != 0xFFFF ||
            At<std::uint8_t>(NextRoom) != 0xA5 || At<std::uint8_t>(Entering) || At<std::uint8_t>(Fade)) return {};
        c.net = At<Address>(NetMgr);
        if (!Object(c.net, Connected2 + 1) ||
            At<std::uint8_t>(c.net + Mode) != 2 || At<std::uint8_t>(c.net + Mode + 1) != 6 ||
            !(At<std::uint8_t>(c.net + 0x7874 + 9) & (1u << 2)) ||
            !At<std::uint8_t>(c.net + Connected1) || !At<std::uint8_t>(c.net + Connected2)) return {};
        c.own = At<std::uint8_t>(c.net + LocalIndex);
        c.registered = At<std::uint8_t>(c.net + Registered);
        c.active = At<std::uint8_t>(c.net + Active);
        if (c.own >= 4 || c.registered > 15 || c.active > 15) return {};
        c.framework = At<Address>(Framework);
        if (!Object(c.framework, 0x20)) return {};
        c.system = At<Address>(c.framework + 0x1C);
        // 純正の島の作成・参加の成功経路だけが通信係を7へ移す。
        if (!Object(c.system, 0x2D1) || At<std::uint8_t>(c.system + 0x2D0) != 7) return {};
        c.manager = At<Address>(SessionManager);
        if (!Object(c.manager, 0xD0)) return {};
        const auto index = At<std::uint8_t>(c.manager + 0xB5);
        if (index > 2) return {};
        const auto match = At<Address>(c.manager + 0xB8 + 4 * index);
        if (!Object(match, 4) || At<Address>(match) != MatchTable) return {};
        c.id = At<std::uint32_t>(c.system + 0xC + 0x1C);
        if (!c.id || c.id != At<std::uint32_t>(c.manager + 0xC4 + 4 * index)) return {};
        c.stable = c.net == At<Address>(NetMgr) && c.scene == At<Address>(Scene) &&
            c.framework == At<Address>(Framework) && c.system == At<Address>(c.framework + 0x1C) &&
            c.manager == At<Address>(SessionManager) && c.actor == At<Address>(OwnActor) && c.save == At<Address>(OwnSave);
        return c;
    }
    Slot Player(const Context &c, unsigned slot) const {
        Slot value{};
        if (!Eligible(c, slot) || c.net != At<Address>(NetMgr)) return {};
        if (slot != c.own) {
            std::uint8_t mapping = 8;
            if (!Load(Mapping + slot, mapping) || mapping != slot + 3) return {};
            value.mapping = mapping;
        }
        // 純正の対応表から受信済のセーブを取得。保存I/O中は純正がNULLを返す。
        value.save = reinterpret_cast<Address>(reinterpret_cast<Save_GetPlayerByOnlineSlot_t>(Save_GetPlayerByOnlineSlot_addr)(slot));
        if (!Object(value.save, VillageIdOffset + 2)) return {};
        if (slot == c.own && value.save != c.save) return {};
        std::uint16_t player = 0, town = 0;
        std::array<char16_t, 9> name{};
        if (!Load(value.save + PlayerIdOffset, player) || !Load(value.save + VillageIdOffset, town) ||
            !Load(value.save + PlayerIdOffset + 2, name)) return {};
        value.resident = MakeResident(MakePlayerId(player, town), name);
        return value;
    }
};
}
bool Wire() {
    wired.Set(VerifyNative(checks));
    return wired.Get();
}
bool ReadVerified(VerifiedSnapshot &out, std::uint32_t expected) {
    out = {};
    if (!wired.Get()) return false;
    Native native;
    return CollectVerified(native, out, expected);
}
bool Read(Snapshot &out) {
    VerifiedSnapshot next{};
    const bool ok = ReadVerified(next);
    out = next.snapshot;
    return ok;
}
}
