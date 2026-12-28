#include "game/player_call.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::player_call {
namespace {
using namespace generated;
using Address = std::uintptr_t;
constexpr Address CurrentRoomForSlot = 0x005C2714, SaveBusy = 0x006070CC;
constexpr unsigned OwnIndex = 0x13268, NetFlags = 0x1326A, PeerMask = 0x1326C, Queue = 16;
constexpr unsigned PlayerId = 21926, TownId = 21948;
// 通常の送信処理と状態表を照合。コードの書換えは行わない。
constexpr CodeCheck Checks[] = {
    {0x00627544, 16, 0x6DF15034}, {0x00627314, 16, 0x6CEEA707}, {0x006275EC, 16, 0xEDF9F88D},
    {0x00627718, 16, 0x21AAFA26}, {0x00623F80, 16, 0x31976D4E}, {CurrentRoomForSlot, 16, 0x11F5E87C},
    {Net_IsMultiplayer_addr, 16, 0xC8798397}, {Room_GetCurrentId_addr, 16, 0xC4627A1F},
    {vc_A_GETONLINEPLAYERINDEX_addr, 16, 0x49F82929}, {vc_PLAYERINSTANCE_addr, 16, 0xEB5390C5},
    {Save_GetPlayerByOnlineSlot_addr, 16, 0x5CFF65D6}, {0x0068248C, 16, 0x6E423A12},
    {0x006771A4, 16, 0xBBDA2EDB}, {SaveBusy, 16, 0xD1170770}, {Room_HasFlags_addr, 16, 0x0156D352}, {0x0087BE48, 4, 0x8D339230},
    {0x00843BE4, 28, 0x50365D32}, {0x0062764C, 4, 0x88379547},
};
bool ready = false;
template<class T> T At(Address address) { T out; std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(out)); return out; }
bool Writable(Address address, unsigned size) {
    MemInfo a; PageInfo p;
    return R_SUCCEEDED(svcQueryMemory(&a, &p, address)) && a.state != MEMSTATE_FREE &&
        (a.perm & MEMPERM_READ) && (a.perm & MEMPERM_WRITE) && address >= a.base_addr &&
        address - a.base_addr < a.size && size <= a.size - (address - a.base_addr);
}
Address Net() {
    const auto net = At<Address>(g_NetGameMgrPtr_addr);
    return memory::IsHeapPointer(net) && memory::Readable(net, PeerMask + 1) ? net : 0;
}
const std::uint8_t *SlotPacket(unsigned slot) {
    if (slot >= Slots) return nullptr;
    auto *p = reinterpret_cast<const std::uint8_t *(*)(unsigned)>(CurrentRoomForSlot)(slot);
    return memory::Readable(reinterpret_cast<Address>(p), StateBytes) ? p : nullptr;
}
Person ReadPerson(unsigned slot, unsigned own, unsigned room) {
    Person out;
    const auto *packet = SlotPacket(slot);
    if (slot != own && (!packet || packet[0] != room)) return out;
    const auto actor = reinterpret_cast<Address>(reinterpret_cast<void *(*)(unsigned, unsigned)>(vc_PLAYERINSTANCE_addr)(slot, 1));
    if (!memory::Readable(actor, 0x8E2) || !memory::IsClass(actor, "8AcPlayer") ||
        At<std::uint8_t>(actor + 428) != slot || bool(At<std::uint8_t>(actor + 369) & 0x20) != (slot == own)) return out;
    unsigned state = At<std::uint8_t>(actor + 425);
    if (!state || state == 2 || state == 3) return out;
    if (slot != own && (!(At<std::uint8_t>(actor + 102) & 2) || (At<std::uint8_t>(actor + 102) & 0x20))) return out;
    auto *save = reinterpret_cast<Save_GetPlayerByOnlineSlot_t>(Save_GetPlayerByOnlineSlot_addr)(slot);
    const Address data = reinterpret_cast<Address>(save);
    if (!data || !memory::Readable(data + PlayerId, TownId - PlayerId + 2)) return out;
    out.player = At<std::uint16_t>(data + PlayerId);
    out.town = At<std::uint16_t>(data + TownId);
    if (!out.player || !out.town) return {};
    out.actor = actor;
    std::memcpy(out.name.data(), reinterpret_cast<const void *>(data + PlayerId + 2), 18);
    return out;
}
// 同じゲームスレッドから呼ぶ。作りかけの送信が無い時だけ、通常の送信待ち列に一件追加する。
// 全バイトを先に完成し、末尾を公開するまで既存のレコードは変えない。
bool Append(Address net, const Record &record) {
    const auto queue = net + Queue;
    if (net != Net() || !Writable(queue + 4, 8)) return false;
    const QueueState state{At<Address>(queue), At<Address>(queue + 4), At<Address>(queue + 8),
        bool(At<std::uint8_t>(queue + 68) || (At<std::uint8_t>(net + NetFlags) & 1))};
    if (!CanAppend(state) || !memory::IsHeapPointer(state.base) || !Writable(state.committed, record.size())) return false;
    // 通信側の状態が変わっていないことを、書く直前にも見る。
    if (net != Net() || At<Address>(queue) != state.base || At<Address>(queue + 4) != state.committed ||
        At<Address>(queue + 8) != state.cursor || At<std::uint8_t>(queue + 68) || (At<std::uint8_t>(net + NetFlags) & 1)) return false;
    const Address end = state.cursor + record.size();
    // 通常の Begin と同じく、まず仮の末尾を進めて「作りかけ」とする。
    // ゲーム更新と描画は同一フレームの順次実行。送信待ち列はそのスレッドで作る。
    // 受け渡す末尾は全レコードを書き終えた後にだけ進める。
    std::memcpy(reinterpret_cast<void *>(queue + 8), &end, sizeof(end));
    __dmb();
    std::memcpy(reinterpret_cast<void *>(state.committed), record.data(), record.size());
    __dmb();
    std::memcpy(reinterpret_cast<void *>(queue + 4), &end, sizeof(end));
    return true;
}
}
bool Wire() { return ready = VerifyNative(Checks); }
bool Read(Snapshot &out) {
    out = {};
    if (!ready) return false;
    const auto net = Net();
    if (!net || !reinterpret_cast<int (*)()>(Net_IsMultiplayer_addr)() || reinterpret_cast<int (*)()>(SaveBusy)()) return false;
    const unsigned own = player::LocalIndex();
    if (own >= Slots || At<std::uint8_t>(net + OwnIndex) != own) return false;
    const auto &fields = switch_watch::Fields;
    if (At<std::uint8_t>(fields[switch_watch::NextRoom].address) < 0xA5 || At<std::uint16_t>(fields[switch_watch::Requested].address) != 0xFFFF) return false;
    const Address scene = At<Address>(fields[switch_watch::Scene].address);
    const unsigned room = reinterpret_cast<Room_GetCurrentId_t>(Room_GetCurrentId_addr)();
    if (!scene || room >= 0xA5 || reinterpret_cast<Room_HasFlags_t>(Room_HasFlags_addr)(0x10, int(room))) return false;
    out.net = net; out.scene = scene; out.room = room; out.own = own;
    const unsigned others = At<std::uint8_t>(net + PeerMask);
    for (unsigned i = 0; i < Slots; ++i) if (i == own || (others & (1u << i))) out.people[i] = ReadPerson(i, own, room);
    if (!out.people[own].Present() || !player::Position(out.xyz)) return false;
    return out.Ready();
}
Result Run(const Snapshot &selected, unsigned target) {
    if (!ready) return Result::Unsupported;
    Snapshot now;
    if (!Read(now) || !SameSelection(selected, now, target)) return Result::NotReady;
    // 相手の現在の状態パケット（ゲーム自身が編集用に写す actor+2236）を控える。
    Snapshot latest;
    if (!Read(latest) || !SameSelection(now, latest, target)) return Result::NotReady;
    const Address source = latest.people[target].actor + 2236;
    if (!memory::Readable(source, StateBytes)) return Result::NotReady;
    Packet packet;
    std::memcpy(packet.data(), reinterpret_cast<const void *>(source), packet.size());
    Record record;
    if (!BuildRecord(latest, target, packet, record)) return Result::NotReady;
    return Append(latest.net, record) ? Result::Ok : Result::Failed;
}
} // namespace gohan::game::player_call
