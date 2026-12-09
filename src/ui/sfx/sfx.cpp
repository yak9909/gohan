#include "ui/sfx/sfx.hpp"
#include <algorithm>
#include <cmath>
#ifdef __3DS__
#include "sfx_data.hpp"
#include <CTRPluginFramework.hpp>
#include <cstring>
#include <new>
#endif

namespace gohan::ui::sfx {
Grain GrainClock::Step(float raw, std::uint32_t now) {
    Grain g;
    // 速さをならして使う（同じ所を押し続けた時の手ブレの、一瞬の小さな動きでは鳴らさない）。
    smooth_ = raw <= 0.0f ? 0.0f : smooth_ + (raw - smooth_) * 0.35f;
    const float v = smooth_;
    if (v < QuietMmPerSecond) {
        running_ = false;
        return g;
    }
    // 動き始めは今すぐ、以後は粒の半分ごと（2 つのチャンネルで交互に重ね、切れ目を作らない）。
    if (running_ && static_cast<std::int32_t>(now - next_) < 0) return g;
    const float t = std::min(1.0f, (v - QuietMmPerSecond) / 120.0f);
    g.play = true;
    g.hard = v >= HardMmPerSecond;
    // 普段は小さく、激しく動かした時だけ少し大きくする（2026-12-10 利用者の指示で下げた）。
    g.volume = 0.05f + 0.25f * std::pow(t, 1.6f);
    g.speed = 0.85f + 0.4f * t;                   // 速いほど高い（明るい）
    g.channel = channel_;
    channel_ ^= 1u;
    running_ = true;
    next_ = now + static_cast<std::uint32_t>(GrainMs / g.speed / 2.0f);
    return g;
}

#ifdef __3DS__
namespace {
using CTRPluginFramework::DirectSoundModifiers;
using CtrSound = CTRPluginFramework::Sound;
// CSND の直接再生のチャンネル（0〜3）。1 回の音は 0・1 を交互、擦る音の粒は 2・3 を交互。
constexpr unsigned OneShotChannels[] = {0, 1}, GrainChannels[] = {2, 3};
constexpr std::uint32_t Priority = 16;

struct Loaded {
    CtrSound *sound = nullptr;
};
Loaded clips[static_cast<unsigned>(data::Sound::Count)][2];
bool loaded = false;
unsigned next_one_shot = 0, variant = 0;
GrainClock clock;

// 3gx の中の BCWAV を、CTRPF が自分の音を読むのと同じくヒープへ写してから使う。
void Load() {
    if (loaded) return;
    loaded = true;
    for (unsigned s = 0; s < static_cast<unsigned>(data::Sound::Count); ++s) {
        const auto &v = data::kSounds[s];
        for (std::size_t i = 0; i < v.count && i < 2; ++i) {
            auto *copy = static_cast<std::uint8_t *>(::operator new(v.clips[i].size, std::nothrow));
            if (!copy) continue;
            std::memcpy(copy, v.clips[i].bytes, v.clips[i].size);
            auto *sound = new (std::nothrow) CtrSound(copy, 1);
            if (sound && sound->GetLoadStatus() == CtrSound::CWAVStatus::SUCCESS) clips[s][i].sound = sound;
        }
    }
}

CtrSound *Pick(data::Sound which) {
    const auto s = static_cast<unsigned>(which);
    CtrSound *a = clips[s][0].sound, *b = clips[s][1].sound;
    if (!b) return a;
    variant ^= 1u;
    return variant ? b : a;
}

void PlayOn(CtrSound *sound, unsigned channel, float volume, float speed) {
    if (!sound) return;
    DirectSoundModifiers m;
    m.speedMultiplier = speed;
    m.leftChannelVolume = m.rightChannelVolume = std::clamp(volume, 0.0f, 1.0f);
    sound->PlayDirectly(0, -1, channel, Priority, m);
}
} // namespace

void Play(Sound sound, float volume) {
    Load();
    data::Sound which = data::Sound::ClickDown;
    switch (sound) {
    case Sound::ClickDown: which = data::Sound::ClickDown; break;
    case Sound::ClickUp: which = data::Sound::ClickUp; break;
    case Sound::Wheel: which = data::Sound::Wheel; break;
    case Sound::Place: which = data::Sound::Place; break;
    }
    // 同じ音の繰り返しが機械的に聞こえないよう、高さを少しだけ揺らす（±3%）。
    static unsigned jitter = 0;
    jitter = jitter * 1103515245u + 12345u;
    const float speed = 0.97f + 0.06f * static_cast<float>((jitter >> 16) & 255u) / 255.0f;
    PlayOn(Pick(which), OneShotChannels[next_one_shot], volume, speed);
    next_one_shot ^= 1u;
}

void Slide(float v, std::uint32_t now) {
    const Grain g = clock.Step(v, now);
    if (!g.play) return;
    Load();
    PlayOn(Pick(g.hard ? data::Sound::SlideHard : data::Sound::SlideSoft), GrainChannels[g.channel], g.volume, g.speed);
}
#else
void Play(Sound, float) {}
void Slide(float v, std::uint32_t now) {
    static GrainClock clock;
    (void)clock.Step(v, now);
}
#endif
} // namespace gohan::ui::sfx
