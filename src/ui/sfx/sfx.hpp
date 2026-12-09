#pragma once
#include <cstdint>

// デスクトップのマウスの効果音（出典は assets/sfx/CREDITS.md）。CTRPF の CSND の直接再生で鳴らす。
// 呼び出しはゲームの描画スレッド（menu_screen の毎フレームの処理）から。PC では何もしない。
namespace gohan::ui::sfx {
enum class Sound : unsigned { ClickDown, ClickUp, Wheel, Place };
// 1 回鳴らす。volume は 0〜1。変わり種がある音は鳴らすたびに選ぶ。
void Play(Sound sound, float volume = 1.0f);

// 擦る音: 指の速さ（mm/s、0 で止まる）を毎フレーム渡す。短い擦る音の粒を 2 つのチャンネルで交互に重ね、
// 粒ごとに速さから音量・高さ・硬さ（柔らかい音と硬い音）を決める。
void Slide(float mm_per_second, std::uint32_t now_ms);

// 擦る音の粒の決め方（PC の試験用に分けた純粋な部分）。
struct Grain {
    bool play = false;
    bool hard = false;      // 硬い音（速い時）
    float volume = 0.0f;    // 0〜1
    float speed = 1.0f;     // 再生の速さ（高さ）
    unsigned channel = 0;   // 0 か 1（交互）
};
class GrainClock {
  public:
    // 粒の長さ（等速で鳴らした時、ms）。
    static constexpr float GrainMs = 300.0f;
    static constexpr float QuietMmPerSecond = 12.0f; // ならした速さがこれより遅いと鳴らさない（手ブレ程度は鳴らさない）
    static constexpr float HardMmPerSecond = 70.0f;  // これより速いと硬い音
    Grain Step(float mm_per_second, std::uint32_t now_ms);

  private:
    std::uint32_t next_ = 0;
    float smooth_ = 0.0f; // ならした速さ
    bool running_ = false;
    unsigned channel_ = 0;
};
} // namespace gohan::ui::sfx
