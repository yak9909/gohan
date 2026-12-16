#include "game/sd_file.hpp"
#include <utility>

namespace gohan::game {
void SdFile::Request() {
    if (state_ != State::Ready) state_ = State::Loading;
}
void SdFile::Want(const char *name) {
    Drop();
    name_ = name;
    state_ = State::Loading;
}
void SdFile::Drop() {
    if (started_) stale_ = true;
    data_ = {};
    state_ = State::Idle;
}
core::files::Buffer SdFile::Take() {
    state_ = State::Idle;
    return std::move(data_);
}
void SdFile::Poll() {
    using Load = core::files::AsyncLoad::State;
    if (started_ && load_.GetState() == Load::Ready) {
        core::files::Buffer result;
        load_.Take(result);
        started_ = false;
        if (stale_) stale_ = false;
        else {
            data_ = std::move(result);
            state_ = data_ ? State::Ready : State::Failed;
        }
    }
    if (state_ != State::Loading || started_) return;
    char path[96];
    if (!core::files::CommonPath(path, sizeof(path), name_)) { state_ = State::Failed; return; }
    started_ = load_.Start(path, limit_); // 作業の列が満杯なら次のフレームでやり直す
}
} // namespace gohan::game
