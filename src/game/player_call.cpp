#include "game/player_call.hpp"
#include <cmath>
#include <limits>

namespace gohan::game::player_call {
namespace {
bool Pack(float value, std::uint16_t &out) {
    if (!std::isfinite(value) || value < -8192.0f || value > 8191.75f) return false;
    out = std::uint16_t(std::int16_t(value * 4.0f));
    return true;
}
void Put16(Packet &p, unsigned offset, std::uint16_t value) {
    p[offset] = std::uint8_t(value);
    p[offset + 1] = std::uint8_t(value >> 8);
}
}
bool Snapshot::Ready() const {
    std::uint16_t x, z;
    return net && scene && own < Slots && room < 0xA5 && people[own].Present() &&
        std::isfinite(xyz[1]) && Pack(xyz[0], x) && Pack(xyz[2], z);
}
bool Eligible(const Snapshot &s, unsigned target) {
    return s.Ready() && target < Slots && target != s.own && s.people[target].Present() &&
        s.people[target].actor != s.people[s.own].actor;
}
bool SameSelection(const Snapshot &selected, const Snapshot &now, unsigned target) {
    return Eligible(selected, target) && Eligible(now, target) && selected.net == now.net && selected.scene == now.scene &&
        selected.room == now.room && selected.own == now.own && selected.people[now.own].Same(now.people[now.own]) &&
        selected.people[target].Same(now.people[target]);
}
bool BuildRecord(const Snapshot &s, unsigned target, const Packet &current, Record &out) {
    if (!Eligible(s, target) || current[0] != s.room) return false;
    std::uint16_t x, z;
    if (!Pack(s.xyz[0], x) || !Pack(s.xyz[2], z)) return false;
    Packet packet = current;
    packet[0] = std::uint8_t(s.room);
    packet[1] = 0x34; // 到着の動作。位置の X/Z と向きを読んで地面の高さを決める。
    Put16(packet, 2, x);
    Put16(packet, 4, z);
    ++packet[8];
    for (unsigned i = 14; i < packet.size(); ++i) packet[i] = 0;
    packet[14] = 1;
    // ゲームの 6 バイトの見出し。宛先と状態を受け取る本人の番号は同じ。
    out = {};
    out[0] = std::uint8_t(0x33 + target);
    out[1] = StateBytes;
    out[3] = std::uint8_t(target << 2);
    out[4] = std::uint8_t(s.room);
    out[5] = std::uint8_t(target);
    for (unsigned i = 0; i < packet.size(); ++i) out[HeaderBytes + i] = packet[i];
    return true;
}
bool CanAppend(const QueueState &q) {
    return !q.blocked && q.base && q.base <= q.committed && q.committed == q.cursor &&
        q.base <= std::numeric_limits<std::uintptr_t>::max() - QueueBytes &&
        q.committed - q.base <= QueueBytes - Record{}.size();
}
} // namespace gohan::game::player_call
