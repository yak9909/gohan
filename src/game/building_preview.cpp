#include "game/building_preview.hpp"
#include "game/generated/api.hpp"
#include "game/material_tint.hpp"
#include "game/memory.hpp"
#include "game/romfs.hpp"
#include "game/town_buildings.hpp"
#include <cstdio>
#include <cstring>

namespace gohan::game::preview {
namespace {
using namespace generated;
using A = std::uintptr_t;
using U = std::uint32_t;
// 村のセーブの先頭から、役場・駅の今の見た目の番号（u16）。役場は下位 2 ビット、駅はビット 8〜9。
constexpr U GardenLook = 401848;
constexpr U MatColour = 48, MatTev = 72, MatFrag = 80, MatResource = 8, ResLayer = 32;
constexpr U FragFbRead = 300, FragCheckA = 320, FragCheckB = 324, FragBlend = 328, FragBlendColour = 336;
constexpr U ResTevRel = 648, ResTevKey = 712, FragKey = 720, ResColours = 36;
constexpr U BlendConstAlpha = (12u << 16) | (13u << 20) | (1u << 24) | (13u << 28);
U Word(A a) { return *reinterpret_cast<volatile U *>(a); }
void Put(A a, U v) { *reinterpret_cast<volatile U *>(a) = v; }
bool Blends(A frag) {
    const U blend = Word(frag + FragBlend);
    return !(((blend >> 16) & 15) == 1 && ((blend >> 20) & 15) == 0);
}
} // namespace

bool ModelName(std::uint16_t id, char (&out)[48]) {
    const char *base = town::NameOf(id);
    const auto garden = reinterpret_cast<A>(*reinterpret_cast<g_GardenSaveBasePtr_t *>(g_GardenSaveBasePtr_addr));
    const U look = garden >= 0x08000000u && memory::Readable(garden + GardenLook, 2)
        ? *reinterpret_cast<const volatile std::uint16_t *>(garden + GardenLook) : 0;
    if (id == 0x50) std::snprintf(out, sizeof(out), "sobj_officeA%02u", unsigned(look & 3u));
    else if (id == 0x54) std::snprintf(out, sizeof(out), "sobj_stationA%02u", unsigned((look >> 8) & 3u));
    else if (id == 0x4F) std::snprintf(out, sizeof(out), "sobj_reset_cls");
    else std::snprintf(out, sizeof(out), "%s", base);
    return !std::strncmp(out, "fobj_", 5) || !std::strncmp(out, "sobj_", 5);
}

void Paths(const char *model, Source &s) {
    std::snprintf(s.model, sizeof(s.model), "%s", model);
    const bool fobj = !std::strncmp(model, "fobj_", 5);
    std::snprintf(s.paths[LutFile], 96, fobj ? "Strc/fobj/lut/Lut_fieldobj.bcres" : "Strc/sobj/lut/Lut_sobj.bcres");
    std::snprintf(s.paths[TextureFile], 96,
                  fobj ? "Strc/fobj/%s/Textures/season00.bcres" : "Strc/sobj/%s/Textures/season00/season00.bcres", model);
    std::snprintf(s.paths[ModelFile], 96, fobj ? "Strc/fobj/%s/%s.bcres" : "Strc/sobj/%s/%s.bcres", model, model);
}

void ResolveSizes(Source &s) {
    romfs::Session session;
    s.ok = true;
    for (unsigned i = 0; i < Files; ++i) {
        std::uint64_t size = 0;
        const auto status = session.Visit(s.paths[i], [](const romfs::Reader &r, void *out) {
            *static_cast<std::uint64_t *>(out) = r.size;
            return romfs::Failure::None;
        }, &size);
        s.sizes[i] = status.ready && size < 0x01000000u ? U(size) : 0;
        if (!s.sizes[i]) s.ok = false;
    }
}

void MakeTranslucent(const A *materials, unsigned count, std::uint8_t alpha, Translucent &out) {
    out = {};
    for (unsigned k = 0; k < count && k < 32; ++k) {
        const A m = materials[k];
        if (!memory::Readable(m + MatColour, MatFrag + 4 - MatColour)) break;
        const A colour = Word(m + MatColour), frag = Word(m + MatFrag);
        if (!memory::Readable(frag, FragKey + 4) || !memory::Readable(colour, FragKey + 4)) continue;
        if (Word(frag + FragCheckA) != 0x00E40100u || Word(frag + FragCheckB) != 0x803F0100u) continue;
        if (Blends(frag)) {
            // もとから半透明（グロー・炎など）は、ブレンドを置き換えず TEV の最終段でアルファに掛ける。資源は自前なので
            // その場で書き換えてよい。最終段を置き換える形（全段使用）ではアルファに掛けられないので触らない。
            const A tevres = Word(m + MatTev);
            const U rel = memory::Readable(tevres + ResTevRel, 4) ? Word(tevres + ResTevRel) : 0;
            const A tev = tevres + ResTevRel + rel;
            if (!rel || !memory::Readable(tev, sizeof(material::Tev)) || out.const_count >= 32) continue;
            material::Tev work;
            std::memcpy(work.data(), reinterpret_cast<const void *>(tev), sizeof(work));
            const auto plan = material::Prepare(work, std::span<const U, 55>(reinterpret_cast<const U *>(colour + ResColours), 55));
            if (plan == material::Plan::Replace) continue;
            material::ScaleAlpha(work, false);
            std::memcpy(reinterpret_cast<void *>(tev), work.data(), sizeof(work));
            Put(tevres + ResTevKey, 0); // TEV の鍵: 毎回書き出させる
            out.consts[out.const_count++] = colour + ResColours + 4 * 54;
            continue;
        }
        // 深度は書いたまま（奥の面が重なって透けない）。層は 1（不透明の後。資源は自前なので戻さなくてよい）。
        const A res = Word(m + MatResource);
        if (memory::Readable(res + ResLayer, 4)) Put(res + ResLayer, (Word(res + ResLayer) & ~0xFFu) | 1u);
        Put(frag + FragFbRead, 0);
        Put(frag + FragBlend, BlendConstAlpha);
        Put(frag + FragBlendColour, U(alpha) << 24);
        Put(colour + FragKey, 0);
        if (frag != colour) Put(frag + FragKey, 0);
        out.frags[out.frag_count++] = frag;
    }
}

void SetAlpha(const Translucent &t, std::uint8_t alpha) {
    for (unsigned i = 0; i < t.frag_count; ++i) Put(t.frags[i] + FragBlendColour, U(alpha) << 24);
    for (unsigned i = 0; i < t.const_count; ++i) Put(t.consts[i], U(alpha) << 24);
}

bool Pose(std::uint16_t id, unsigned x, unsigned y, std::array<float, 12> &m) {
    const float in[3] = {float(32 * x + 16), town::SpawnHeight(id, x, y), float(32 * y + 16)};
    float out[3] = {in[0], in[1], in[2]};
    std::uint16_t angle = 0;
    const U room = *reinterpret_cast<const std::uint8_t *>(g_CurrentRoomId_addr);
    if (Word(g_RoomFlagTable_addr + 4 * room) & 2)
        angle = reinterpret_cast<std::uint16_t (*)(float *, const float *)>(FieldPosition_ToRenderSpace_addr)(out, in);
    m = {};
    m[0] = m[5] = m[10] = 1;
    m[3] = out[0]; m[7] = out[1]; m[11] = out[2];
    // 橋は、ゲームの橋の実体と同じく、平行移動は x だけで回転が曲面の角度（半径はモデル自身が持つ）。
    if (angle && town::IsBridge(id)) m[7] = m[11] = 0;
    if (angle) reinterpret_cast<void (*)(float *, std::uint16_t)>(Matrix3x4_AppendRotationX16_addr)(m.data(), angle);
    return true;
}
} // namespace gohan::game::preview
