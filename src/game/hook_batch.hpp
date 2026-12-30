#pragma once
#include "game/patch_set.hpp"
#include <span>

namespace gohan::game {
struct CodeCheck { std::uintptr_t address; std::uint32_t length, crc; };
// Redirect: 入口を Mitm と同じ形で横取りするが、元の関数は CTRPF の写し（OriginalFunction）で呼ばない。
// 先頭が PC 相対の関数に使い、呼び手は先頭の命令の結果を自分で補って続きへ戻る入口（アセンブラで書く）を持つ。
enum class HookKind { Hook, Mitm, Redirect };
struct HookSpec { CodeCheck check; std::uintptr_t callback; HookKind kind = HookKind::Hook; std::uint32_t flags = 3; };
// 実機は Pause の間に照合・導入・巻き戻しを行う。PC では同じ境界を代役で検査する。
struct HookBackend {
    bool (*supported)();
    bool (*pause)(); // 自分が停止した時だけ true
    void (*resume)(bool);
    bool (*read)(std::uintptr_t, std::uint8_t &);
    bool (*install)(void *owner, unsigned index, const HookSpec &);
    void (*remove)(void *owner, unsigned index);
};
const HookBackend &NativeHookBackend();
class PausedGame {
  public:
    PausedGame() : resume_(NativeHookBackend().pause()) {}
    ~PausedGame() { NativeHookBackend().resume(resume_); }
  private: bool resume_;
};
bool VerifyCode(const HookBackend &, std::span<const CodeCheck>);
bool PcRelativeInstruction(std::uint32_t word);
class HookBatch {
  public:
    HookBatch(const HookBackend &backend, std::span<const HookSpec> specs) : backend_(backend), specs_(specs) {}
    HookBatch(const HookBatch &) = delete;
    HookBatch &operator=(const HookBatch &) = delete;
    ~HookBatch() { Shutdown(); }
    Result Wire();
    void Shutdown();
    // 呼出元がゲームスレッドを停止した終了境界でのみ使う。フレーム停止待ちはしない。
    void ShutdownStopped();
  private:
    const HookBackend &backend_;
    std::span<const HookSpec> specs_;
    unsigned installed_ = 0;
};
// 関数の入口だけを照合する機能にも共通の停止・タイトル判定を使う。
bool VerifyNative(std::span<const CodeCheck>);
} // namespace gohan::game
