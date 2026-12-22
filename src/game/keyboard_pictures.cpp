#include "game/keyboard_pictures.hpp"
#include "game/hook_batch.hpp"
#include "game/lyt/key_pictures.hpp"
#include "game/memory.hpp"
#include <cstring>

namespace gohan::game::keyboard_pictures {
namespace {
using namespace generated;
// キーボードの +1448 が、今のキー配列の資源の窓口（VRAM へ読み込む版）。
constexpr unsigned Accessor = 1448;
constexpr std::uintptr_t VramAccessor = 0x009005E4;
constexpr std::uintptr_t LayoutKind = 0x00AD0544; // 0 ABC / 1 かな / 2・3 記号 / 4 携帯
// 初めて取る絵は、その場では GPU の転送が頼まれるだけ。済むのを待ってから写す。
constexpr unsigned TransferFrames = 10;
constexpr std::uint32_t VramStart = 0x18000000, VramEnd = 0x18600000, VramToVirtual = 0x07000000;
struct TextureInfo { std::uint32_t unknown, address; std::uint16_t width, height, texture_width, texture_height; std::uint32_t format; };
static_assert(sizeof(TextureInfo) == 20);

const void *held_keyset = nullptr;
std::uint32_t held_kind = 0;
unsigned age = 0;
bool captured = false;
lyt::KeyPictures::Source sources[lyt::KeyPictures::Count];

std::uint32_t Word(const void *address) { std::uint32_t v; std::memcpy(&v, address, 4); return v; }
const void *Pixels(std::uint32_t physical, std::size_t bytes) {
    if (physical < VramStart || physical >= VramEnd || bytes > VramEnd - physical ||
        !memory::Readable(physical + VramToVirtual, bytes)) return nullptr;
    return reinterpret_cast<const void *>(physical + VramToVirtual);
}
bool Capture(std::uint8_t *keyboard, std::uint32_t kind) {
    constexpr const char *names[][2] = {
        {"KtpQweKeySpc.bclim", "KtpQweKeySpcon.bclim"}, {"Ktp50onKeySpc.bclim", "Ktp50onKeySpcon.bclim"},
        {"KtpGrdKeySpc.bclim", "KtpGrdKeySpcon.bclim"}, {"KtpGrdKeySpc.bclim", "KtpGrdKeySpcon.bclim"},
        {"KtpCellKeyOpt01min1.bclim", "KtpCellKeyOpt01min1on.bclim"}};
    if (kind >= std::size(names) || Word(keyboard + Accessor) != VramAccessor) return false;
    for (unsigned i = 0; i < lyt::KeyPictures::Count; ++i) {
        TextureInfo info{};
        reinterpret_cast<nwlyt_ArcResourceAccessor_GetTexture_t>(nwlyt_ArcResourceAccessor_GetTexture_addr)(
            &info, keyboard + Accessor, names[kind][i]);
        if (!info.address) return false;
        sources[i] = {info.address, info.width, info.height, info.texture_width, info.texture_height,
                      static_cast<std::uint8_t>(info.format)};
    }
    return true;
}
} // namespace

bool Supported() {
    const CodeCheck checks[] = {{VramAccessor + 0x10, 4, WordCrc32(nwlyt_ArcResourceAccessor_GetTexture_addr)}};
    return VerifyNative(checks);
}
void Step(std::uint8_t *keyboard, const void *keyset) {
    auto &pictures = lyt::SharedKeyPictures();
    if (!keyset || pictures.Ready() || !pictures.Bound()) {
        held_keyset = nullptr;
        return;
    }
    const auto kind = Word(reinterpret_cast<const void *>(LayoutKind));
    if (keyset != held_keyset || kind != held_kind) {
        held_keyset = keyset;
        held_kind = kind;
        age = 0;
        captured = Capture(keyboard, kind);
        return;
    }
    if (!captured || ++age < TransferFrames) return;
    captured = false; // 写せなくても、この配列では繰り返さない
    pictures.Store(sources, Pixels, reinterpret_cast<lyt::KeyPictures::Prepare>(nwlyt_TexMap_UpdateGpuRegs_addr));
}
bool Ready() { return lyt::SharedKeyPictures().Ready(); }
} // namespace gohan::game::keyboard_pictures
