#pragma once
#include "game/generated/api.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>

// プレイヤーの状態を伝える 38 バイトの知らせと、見た目を変えさせる並び。ゲームに触れない。
// 相手の画面の見た目は、相手が持つこちらのセーブの写しから作られる。写しの見た目を書くのは美容室の状態だけなので、
//   1. 美容室で髪を変える状態 — 抜ける時に、写しの髪型・髪の色・目の色・帽子を書く（顔の飾りは消える）
//   2. 美容室で頭の小物を替える状態 — 抜ける時に、帽子と顔の飾りを書き戻す
//   3. 初めの状態 — 抜ける時に、写しから見た目を作り直す
//   4. 今の本当の状態
// を続けて送る。自分の状態は変えない。相手が改造していなくても変わる。
namespace gohan::game::look_sync {
struct [[gnu::packed]] StatePacket {
    std::uint8_t room, state;
    std::int16_t x, z;
    std::uint16_t angle;
    std::uint8_t serial, flags, unknown[4];
    std::uint8_t args[24];
};
static_assert(sizeof(StatePacket) == 38 && offsetof(StatePacket, serial) == 8 && offsetof(StatePacket, args) == 14);
inline constexpr unsigned LookPackets = 4;

// 通し番号は 1 つずつ進める。4 つ目は current その物で、番号は呼び手が自分の控えにも書く。
inline void LookSequence(const StatePacket &current, const generated::PlayerLookRecord &look, StatePacket (&out)[LookPackets]) {
    constexpr std::uint8_t Barber = 0xB9, HeadGoods = 0xBA, Initial = 0;
    static_assert(sizeof(look.outfit[0]) == 4);
    for (unsigned i = 0; i < LookPackets; ++i) {
        out[i] = current;
        out[i].serial = std::uint8_t(current.serial + 1 + i);
    }
    out[0].state = Barber;
    std::memset(out[0].args, 0, sizeof(out[0].args));
    out[0].args[0] = look.hair_style;
    out[0].args[1] = look.hair_color;
    out[0].args[2] = look.eye_color;
    std::memcpy(out[0].args + 3, &look.outfit[0], 4);
    out[1].state = HeadGoods;
    std::memset(out[1].args, 0, sizeof(out[1].args));
    std::memcpy(out[1].args, &look.outfit[0], 8); // 帽子と顔の飾り
    out[2].state = Initial;
}
} // namespace gohan::game::look_sync
