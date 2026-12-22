// キーの絵の写し（game/lyt/key_pictures）と、自前のキーのタッチ（features/kanji/keys）。
#include "features/kanji/keys.hpp"
#include "game/lyt/key_pictures.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using gohan::game::lyt::KeyPictures;
using gohan::features::kanji::Keys;
using Key = Keys::Key;

namespace {
alignas(128) unsigned char memory[1024];
unsigned char vram[4096];
bool readable = true, flushes = true;
unsigned prepared = 0;
bool Flush(void *, std::size_t) { return flushes; }
std::uint32_t Physical(const void *p) { return 0x1000 + std::uint32_t(static_cast<const unsigned char *>(p) - memory); }
const void *Pixels(std::uint32_t address, std::size_t bytes) {
    return readable && address + bytes <= sizeof(vram) ? vram + address : nullptr;
}
void Prepare(gohan::game::generated::NwLytTexMap *) { ++prepared; }

void Pictures() {
    for (unsigned i = 0; i < sizeof(vram); ++i) vram[i] = static_cast<unsigned char>(i * 7);
    KeyPictures pictures;
    // L4 と LA4。1 枚目は 100 B で、2 枚目は 128 B の境目から。
    const KeyPictures::Source good[] = {{256, 18, 9, 20, 10, 12}, {512, 30, 14, 32, 16, 2}};
    assert(!pictures.Store(good, Pixels, Prepare) && !pictures.Bound());
    assert(!pictures.Bind(memory + 1, 512, Flush, Physical) && pictures.Bind(memory, 128 + 512, Flush, Physical));
    readable = false; assert(!pictures.Store(good, Pixels, Prepare) && !pictures.Ready()); readable = true;
    flushes = false; assert(!pictures.Store(good, Pixels, Prepare) && !pictures.Ready()); flushes = true;
    auto bad = good[1];
    bad.format = 14;
    const KeyPictures::Source unknown[] = {good[0], bad};
    assert(!pictures.Store(unknown, Pixels, Prepare));
    bad = good[1]; bad.image_width = 33;
    const KeyPictures::Source wide[] = {good[0], bad};
    assert(!pictures.Store(wide, Pixels, Prepare) && !pictures.Ready());
    prepared = 0;
    assert(pictures.Store(good, Pixels, Prepare) && pictures.Ready() && prepared == 2);
    assert(!std::memcmp(memory, vram + 256, 100) && !std::memcmp(memory + 128, vram + 512, 512));
    assert(pictures.Map(1).texture_address == 0x1080 && pictures.Map(1).sampler_bits == 0x290 && pictures.Map(1).image_width == 30);
    // 1 度写した物は書き換えない。
    vram[256] ^= 0xFF;
    assert(pictures.Store(good, Pixels, Prepare) && memory[0] != vram[256] && prepared == 2);
    pictures.Unbind();
    assert(!pictures.Ready() && !pictures.Bound());
    // 1 B でも入り切らなければ写さない。
    assert(pictures.Bind(memory, 128 + 511, Flush, Physical) && !pictures.Store(good, Pixels, Prepare));
}

void Touches() {
    Keys keys;
    gohan::ui::input::Snapshot pad{};
    const auto at = [&](int x, int y) { pad.touching = true; pad.x = static_cast<decltype(pad.x)>(x); pad.y = static_cast<decltype(pad.y)>(y); };
    std::uint32_t now = 1000;
    // 全選択は、キーの上で離した時。
    at(290, 55);
    assert(keys.Touch(pad, 0, now) == Key::None && keys.Capturing() && keys.Shown() == Key::SelectAll);
    pad = {};
    assert(keys.Touch(pad, 0, now) == Key::SelectAll && !keys.Capturing());
    // 外へ出て離したら何もしない。外から入っても押した事にしない。
    at(290, 55); keys.Touch(pad, 0, now);
    at(200, 100); keys.Touch(pad, 0, now);
    assert(keys.Capturing() && keys.Shown() == Key::None);
    pad = {}; assert(keys.Touch(pad, 0, now) == Key::None);
    at(200, 100); keys.Touch(pad, 0, now);
    at(290, 55); keys.Touch(pad, 0, now);
    assert(!keys.Capturing());
    pad = {}; assert(keys.Touch(pad, 0, now) == Key::None);
    // 左右は押した瞬間、200 ms 後から 60 ms ごと。
    at(305, 10);
    assert(keys.Touch(pad, 0, now) == Key::Right);
    assert(keys.Touch(pad, 0, now + 199) == Key::None && keys.Touch(pad, 0, now + 200) == Key::Right);
    assert(keys.Touch(pad, 0, now + 259) == Key::None && keys.Touch(pad, 0, now + 260) == Key::Right);
    pad = {}; assert(keys.Touch(pad, 0, now + 300) == Key::None && !keys.Capturing());
    // 開閉のずれ。
    at(285, 30); assert(keys.Touch(pad, 20, now) == Key::Left);
    // 止めた時に押されたままの指は、離すまで効かない。
    keys.Cancel(true);
    assert(keys.Touch(pad, 20, now + 500) == Key::None && !keys.Capturing());
}
} // namespace

int main() {
    Pictures();
    Touches();
    std::puts("key pictures: OK");
}
