#pragma once
#include "game/card_native.hpp"


namespace gohan::game::card {
// 専用入力とカードを同時に開かず、元の本人にだけ戻す。
enum class EditState { Idle, Closing, Input, Reopening, Returning };
enum class EditPoll { Pending, Finished, Failed };
struct EditBackend {
    Field (*selection)(std::uintptr_t &owner);
    bool (*available)(Field, std::uintptr_t owner);
    bool (*sameOwner)(std::uintptr_t owner);
    bool (*close)();
    EditPoll (*closed)();
    bool (*openInput)(Field, std::uintptr_t owner);
    EditPoll (*pollInput)(Field);
    EditPoll (*openCard)();
    EditPoll (*returned)();
    // 中断はこの仕事が開いた窓・確保した資源だけを対象にする。
    void (*abortInput)(Field);
    void (*abortCard)();
};
class Editor {
public:
    void Step(const EditBackend &);
    void Stop(const EditBackend &);
    EditState State() const { return state_; }
private:
    void Reset();
    EditState state_ = EditState::Idle;
    Field field_ = Field::None;
    std::uintptr_t owner_ = 0;
};
bool EditWire();
void EditStep(bool blocked);
bool EditStop(); // ゲームのスレッドから排出を進め、専用窓が残っていなければ true。
void EditShutdown();
} // namespace gohan::game::card
