#include "ui/game_label.hpp"
namespace gohan::ui {
bool GameLabel::Declare(unsigned owner, std::vector<LabelLine> lines) {
    core::LockGuard lock(mutex_);
    if (stopping_ || owner >= owners_.size()) return false;
    unsigned count = lines.size();
    for (unsigned i = 0; i < owners_.size(); ++i) if (i != owner) count += owners_[i].size();
    if (count > 8) return false;
    if (owners_[owner] == lines) return true; // 同じ中身なら出し直さない
    owners_[owner] = std::move(lines); ++revision_; return true;
}
void GameLabel::Stop() {
    core::LockGuard lock(mutex_);
    stopping_ = true; for (auto &o : owners_) std::vector<LabelLine>().swap(o); panel_.Stop();
}
bool GameLabel::Drained() { core::LockGuard lock(mutex_); return panel_.Drained(); }
bool GameLabel::Cleanup() { core::LockGuard lock(mutex_); panel_.Request(false); return panel_.Drained(); }
void GameLabel::Step(const LeaseStatus &lease) {
    if (!mutex_.TryLock()) return;
    // 宣言があるのに箱が出ていない（片付け・組み立ての失敗で引っ込んだ）なら、約 0.5 秒ごとに出し直す。
    bool any = false;
    for (const auto &o : owners_) any = any || !o.empty();
    if (revision_ == applied_ && any && !stopping_ && !closing_ && !panel_.Wanted() && panel_.Drained()) {
        if (++retry_ >= RetryFrames) { retry_ = 0; ++revision_; }
    } else retry_ = 0;
    if (revision_ != applied_) {
        std::vector<LabelLine> lines;
        for (const auto &o : owners_) lines.insert(lines.end(), o.begin(), o.end());
        // 出ている箱の数と段が同じなら、出したまま文字と色だけ書き換える（出入りをやり直さない）。
        if (!stopping_ && !closing_ && panel_.Visible() && panel_.Wanted() && !lines.empty() && content_.Retext(lines))
            applied_ = revision_;
        else if (!panel_.Drained()) { panel_.Request(false); closing_ = true; }
        else if (!stopping_) {
            closing_ = false;
            if (lines.empty()) { applied_ = revision_; panel_.Request(false); }
            else if (content_.Set(std::move(lines))) { applied_ = revision_; panel_.Request(true); }
        }
    }
    panel_.Step(lease); mutex_.Unlock();
}
}
