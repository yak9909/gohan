#include "game/card_edit.hpp"

namespace gohan::game::card {
void Editor::Reset() {
    state_ = EditState::Idle;
    field_ = Field::None;
    owner_ = 0;
}
void Editor::Stop(const EditBackend &backend) {
    if (state_ == EditState::Input) backend.abortInput(field_);
    if (state_ != EditState::Idle) backend.abortCard();
    Reset();
}
void Editor::Step(const EditBackend &backend) {
    if (state_ == EditState::Idle) {
        std::uintptr_t owner = 0;
        const auto selected = backend.selection(owner);
        if (selected == Field::None) return;
        if (!owner || !backend.sameOwner(owner) || !backend.available(selected, owner) || !backend.close()) {
            backend.abortCard(); // 決定を受け取った後、開始できない場合も捕捉を返す。
            return;
        }
        field_ = selected;
        owner_ = owner;
        state_ = EditState::Closing;
        return;
    }
    if (!backend.sameOwner(owner_)) { Stop(backend); return; }
    switch (state_) {
    case EditState::Closing:
        switch (backend.closed()) {
        case EditPoll::Pending: return;
        case EditPoll::Failed: Stop(backend); return;
        case EditPoll::Finished: break;
        }
        if (backend.available(field_, owner_) && backend.openInput(field_, owner_)) state_ = EditState::Input;
        else state_ = EditState::Reopening;
        break;
    case EditState::Input:
        switch (backend.pollInput(field_)) {
        case EditPoll::Pending: return;
        case EditPoll::Failed: backend.abortInput(field_); break;
        case EditPoll::Finished: break;
        }
        state_ = EditState::Reopening;
        break;
    case EditState::Reopening:
        switch (backend.openCard()) {
        case EditPoll::Pending: return;
        case EditPoll::Failed: Stop(backend); return;
        case EditPoll::Finished: state_ = EditState::Returning; break;
        }
        break;
    case EditState::Returning:
        switch (backend.returned()) {
        case EditPoll::Pending: return;
        case EditPoll::Failed: Stop(backend); return;
        case EditPoll::Finished: Reset(); break;
        }
        break;
    case EditState::Idle: break;
    }
}
} // namespace gohan::game::card
