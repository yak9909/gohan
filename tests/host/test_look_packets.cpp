// 見た目を通信相手へ伝える知らせの並び。
#include "game/look_packets.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::look_sync;

int main() {
    std::uint8_t raw[38];
    for (unsigned i = 0; i < sizeof(raw); ++i) raw[i] = std::uint8_t(i + 1);
    raw[8] = 0xFE; // 通し番号は 1 バイトで回る
    StatePacket current;
    std::memcpy(&current, raw, sizeof(raw));

    gohan::game::generated::PlayerLookRecord look{};
    look.hair_style = 20;
    look.hair_color = 7;
    look.face = 9;
    look.eye_color = 3;
    const std::uint8_t goods[8] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
    std::memcpy(&look.outfit[0], goods, sizeof(goods));

    StatePacket packets[LookPackets];
    LookSequence(current, look, packets);
    std::uint8_t bytes[LookPackets][38];
    std::memcpy(bytes, packets, sizeof(bytes));

    const std::uint8_t serials[LookPackets] = {0xFF, 0x00, 0x01, 0x02}, states[LookPackets] = {0xB9, 0xBA, 0x00, raw[1]};
    for (unsigned i = 0; i < LookPackets; ++i) {
        assert(bytes[i][8] == serials[i] && bytes[i][1] == states[i]);
        for (unsigned k = 0; k < 14; ++k) if (k != 1 && k != 8) assert(bytes[i][k] == raw[k]); // 部屋・位置・向きは今のまま
    }
    const std::uint8_t barber[8] = {20, 7, 3, 0x11, 0x22, 0x33, 0x44, 0};
    assert(!std::memcmp(bytes[0] + 14, barber, sizeof(barber)) && !std::memcmp(bytes[1] + 14, goods, sizeof(goods)));
    for (unsigned k = 22; k < 38; ++k) assert(!bytes[0][k] && !bytes[1][k]);
    for (unsigned i = 2; i < LookPackets; ++i) assert(!std::memcmp(bytes[i] + 14, raw + 14, 24));
    std::puts("look_packets: ok");
}
