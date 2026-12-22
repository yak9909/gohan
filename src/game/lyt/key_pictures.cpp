#include "game/lyt/key_pictures.hpp"
#include <cstring>

namespace gohan::game::lyt {
namespace {
// 形式ごとの 1 画素のビット数（L8 A8 LA4 LA8 HILO8 RGB565 RGB8 RGBA5551 RGBA4 RGBA8 ETC1 ETC1A4 L4 A4）。
constexpr std::uint8_t PixelBits[] = {8, 8, 8, 16, 16, 16, 24, 16, 16, 32, 4, 8, 4, 4};
constexpr unsigned LinearClamp = 0x90;
std::size_t Bytes(const KeyPictures::Source &s) {
    if (s.format >= sizeof(PixelBits) || !s.address || !s.image_width || !s.image_height ||
        s.image_width > s.texture_width || s.image_height > s.texture_height) return 0;
    return std::size_t(s.texture_width) * s.texture_height * PixelBits[s.format] / 8;
}
} // namespace
bool KeyPictures::Bind(void *memory, std::size_t bytes, Flush flush, Physical physical) {
    Unbind();
    if (!memory || !bytes || !flush || !physical || reinterpret_cast<std::uintptr_t>(memory) % 128) return false;
    memory_ = static_cast<std::uint8_t *>(memory);
    bytes_ = bytes;
    flush_ = flush;
    physical_ = physical;
    return true;
}
void KeyPictures::Unbind() { *this = {}; }
bool KeyPictures::Store(const Source (&sources)[Count], Pixels pixels, Prepare prepare) {
    if (ready_ || !memory_) return ready_;
    std::size_t used = 0;
    for (unsigned i = 0; i < Count; ++i) {
        const auto &s = sources[i];
        const auto bytes = Bytes(s);
        if (!bytes || bytes > bytes_ - used) return false;
        const void *from = pixels(s.address, bytes);
        auto *to = memory_ + used;
        if (!from) return false;
        std::memcpy(to, from, bytes);
        const auto address = physical_(to);
        if (!address || !flush_(to, bytes)) return false;
        auto &map = maps_[i];
        map = {};
        map.texture_address = address;
        map.image_width = s.image_width;
        map.image_height = s.image_height;
        map.texture_width = s.texture_width;
        map.texture_height = s.texture_height;
        map.sampler_bits = unsigned(s.format) << 8 | LinearClamp;
        prepare(&map);
        const auto next = (used + bytes + 127) / 128 * 128;
        used = next < bytes_ ? next : bytes_;
    }
    ready_ = true;
    return true;
}
KeyPictures &SharedKeyPictures() {
    static KeyPictures pictures;
    return pictures;
}
} // namespace gohan::game::lyt
