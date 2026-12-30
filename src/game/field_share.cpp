#include "game/field_share.hpp"
#include "game/field_items.hpp"
#include "game/field_share_rules.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/villager_plan.hpp"

namespace gohan::game::field_share {
namespace {
using villager::ItemWord;
constexpr std::uintptr_t SendPacket = 0x00623F80, ActingPlayer = 0x005C3154;
constexpr int PacketPlace = 58, PacketErase = 0x47;
constexpr unsigned Everyone = 4;
constexpr std::uint8_t Village = 0; // エディターが書き替えるのは、村のマスだけ
constexpr std::uint8_t Flight = 120; // 飛んでいる物が、相手の画面でも着き終わるまで
constexpr CodeCheck Checks[] = {{SendPacket, 32, 0x40031BBE}, {ActingPlayer, 32, 0xE0281AA2}};
bool ready = false;

bool Shared() { return reinterpret_cast<int (*)()>(generated::Net_IsMultiplayer_addr)() != 0; }
void Send(const Change &change) {
    if (!Shared()) return;
    const auto send = reinterpret_cast<int (*)(int, unsigned, const void *, unsigned)>(SendPacket);
    const ItemWord item{std::uint16_t(change.value), std::uint16_t(change.value >> 16)};
    const villager::Cell cell{change.x, change.y};
    if (change.erase) { // 受けた側は、同じ物がまだあれば、マスを空にして絵も消す
        alignas(4) const auto notice = villager::MakeErase(item, Village, cell);
        send(PacketErase, Everyone, &notice, sizeof(notice));
        return;
    }
    // 置いた人がその場にいない知らせだと、受けた側は演出なしで物だけを入れる。4 人そろっていれば「大きくなって出る」。
    unsigned who = unsigned(reinterpret_cast<generated::vc_A_GETONLINEPLAYERINDEX_t>(generated::vc_A_GETONLINEPLAYERINDEX_addr)());
    for (int i = 3; i >= 0; --i) if (!reinterpret_cast<std::uintptr_t (*)(int, int)>(ActingPlayer)(i, 1)) { who = unsigned(i); break; }
    alignas(4) const auto notice = villager::MakePlace(item, who, Village, cell);
    send(PacketPlace, Everyone, &notice, sizeof(notice));
}
bool Empty(std::uint8_t x, std::uint8_t y) {
    std::uint32_t value;
    return field_items::Read(x, y, value) && (value & 0x7FFF) == ItemWord{}.id;
}
const Port port{Send, Empty};
Outbox outbox(port);
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
void Step() { if (ready) outbox.Step(); }
void Clear() { ready = false; outbox.Clear(); }
unsigned SecondsLeft() { return unsigned(outbox.Waiting() / (Outbox::PerFrame * 30)); }
bool Busy() { return outbox.Waiting() != 0; }
void Erased(int x, int y, std::uint32_t value, bool moving) {
    if (ready && Shared()) outbox.Add({value, std::uint8_t(x), std::uint8_t(y), true, moving ? Flight : std::uint8_t(0)});
}
void Placed(int x, int y, std::uint32_t value) {
    // モデルの無い物は、4 人そろっている時の演出で相手のゲームが止まるので、送らない。
    if (ready && Shared() && field_items::HasModel(std::uint16_t(value))) outbox.Add({value, std::uint8_t(x), std::uint8_t(y), false, 0});
}
} // namespace gohan::game::field_share
