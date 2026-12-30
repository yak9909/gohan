#pragma once
#include "game/reaction_exit.hpp"
#include <cstdint>

namespace gohan::features::player_switch {
enum class PickStage { Idle, Preparing, Choosing, Returning };
enum class PickAction { Wait, Show, Request, Reject, Timeout, Changed };
class PickFlow {
  public:
    static constexpr unsigned Limit = 300;
    PickStage At() const { return stage_; }
    std::uint32_t Generation() const { return generation_; }
    unsigned Resident() const { return resident_; }
    void Begin() { Reset(); stage_ = PickStage::Preparing; }
    void Reset() { stage_ = PickStage::Idle; frames_ = generation_ = resident_ = 0; }
    PickAction Prepare(game::reaction_exit::State native, bool free, bool field) {
        using game::reaction_exit::State;
        if (stage_ != PickStage::Preparing) return PickAction::Wait;
        if (!free) return PickAction::Changed;
        if (native == State::Unsupported) return PickAction::Reject;
        if (native == State::Clear && field) return PickAction::Show;
        return Delay();
    }
    void Shown(std::uint32_t generation) { stage_ = PickStage::Choosing; generation_ = generation; frames_ = 0; }
    PickAction Choose(std::uint32_t generation, bool inUse, bool waiting) {
        if (stage_ != PickStage::Choosing) return PickAction::Wait;
        if (generation != generation_) return PickAction::Changed;
        if (!inUse) return PickAction::Reject;
        if (!waiting) { frames_ = 0; return PickAction::Wait; }
        return Delay();
    }
    void Selected(unsigned resident) { stage_ = PickStage::Returning; resident_ = resident; frames_ = 0; }
    PickAction Returned(std::uint32_t generation, bool free, bool field) {
        if (stage_ != PickStage::Returning) return PickAction::Wait;
        if (generation != generation_) return PickAction::Changed;
        if (free && field) return PickAction::Request;
        return Delay();
    }

  private:
    PickAction Delay() { return ++frames_ >= Limit ? PickAction::Timeout : PickAction::Wait; }
    PickStage stage_ = PickStage::Idle;
    std::uint32_t generation_ = 0;
    unsigned frames_ = 0, resident_ = 0;
};
} // namespace gohan::features::player_switch