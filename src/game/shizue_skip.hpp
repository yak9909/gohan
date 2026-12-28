#pragma once
#include "game/patch_set.hpp"

namespace gohan::game::shizue_skip {
struct Exit { void *manager = nullptr; int slot = -1; };
// ゲームが返す保存領域・固定領域を、配置場所を決めつけずに検証する。
struct ExitAccess {
    void *(*save)();
    void *(*garden)();
    int (*slot)(void *, void *);
    void *(*manager)();
    bool (*readable)(std::uintptr_t, std::size_t);
};
// 村へ出る前に、ほかの機能が待たせる口。Shut はこの画面の間スキップしない（会話を普通に進めてもらう）。
enum class Gate { Open, Wait, Shut };
bool ResolveExit(const ExitAccess &, Exit &);
struct Access {
    unsigned (*room)();
    bool (*resolve)(Exit &);
    bool (*prepared)();
    void (*prepare)();
    void (*use_exit)(const Exit &);
    Gate (*gate)() = nullptr;
};
class Sequence {
  public:
    explicit Sequence(Access access) : access_(access) {}
    bool Step(bool enabled);
    void Reset() { stable_ = 0; fired_ = false; }
  private:
    Access access_;
    unsigned stable_ = 0;
    bool fired_ = false;
};
bool Wire();
void Shutdown();
Result Set(bool on);
void SetGate(Gate (*gate)()); // nullptr = 待たない
// 実際に退場を要求する直前の知らせ。通常のしずえ会話には作用しない。
void SetExitObserver(void (*observer)());
bool IsActive();
// 描画側は完了通知だけを受け取る。ゲームの関数は呼ばない。
bool TakeNotice();
} // namespace gohan::game::shizue_skip
