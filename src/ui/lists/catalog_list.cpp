#include "ui/lists/catalog_list.hpp"
#include "game/chat.hpp"
#include <algorithm>
namespace gohan::ui::lists {
bool CatalogList::Show(std::vector<Row> rows, std::string label, bool extras, bool confirm_with_a, bool over_chat) {
    core::LockGuard lock(mutex_);
    if (stopping_ || rows.empty() || rows.size() > 512) return false;
    // 重ね方は貸し出しを返してからでないと替えられない。
    if (over_chat != panel_.Top() && !panel_.Drained()) return false;
    model_.Set(std::move(rows)); label_ = std::move(label); extras_ = extras; wanted_ = true; decision_ = -1;
    confirm_with_a_ = confirm_with_a; over_chat_ = over_chat;
    return true;
}
bool CatalogList::InUse() { core::LockGuard lock(mutex_); return wanted_ || !panel_.Drained(); }
int CatalogList::Selected() { core::LockGuard lock(mutex_); return selected_; }
void CatalogList::Select(int row) { core::LockGuard lock(mutex_); select_ = row; }
void CatalogList::Close() { core::LockGuard lock(mutex_); wanted_ = false; }
void CatalogList::Stop() { core::LockGuard lock(mutex_); wanted_ = false; stopping_ = true; panel_.Stop(); }
bool CatalogList::Drained() { core::LockGuard lock(mutex_); return panel_.Drained(); }
bool CatalogList::Cleanup() { Close(); return Drained(); }
int CatalogList::TakeDecision() { core::LockGuard lock(mutex_); const int v = decision_; decision_ = -1; return v; }
void CatalogList::Step(const LeaseStatus &lease, unsigned dirs, unsigned now, bool touching, int x, int y, bool confirm, bool input_enabled) {
    if (!mutex_.TryLock()) return;
    // チャットの上の一覧は、チャットが消えたら退場のアニメを待たずに描くのをやめる。
    if (panel_.Top() && !panel_.Drained() && !game::chat::Open()) { wanted_ = false; panel_.Abort(); }
    const bool changed = generation_ != model_.Generation();
    if (changed && !panel_.Drained()) panel_.Request(false);
    if (panel_.Drained()) { panel_.SetTop(over_chat_); content_.SetFront(over_chat_); }
    if (wanted_ && panel_.Drained()) {
        std::vector<game::CatalogRow> rows;
        for (unsigned i = 0; i < model_.Size(); ++i) {
            const auto &r = model_.At(i); rows.push_back({r.text, r.prefix, r.extra, r.message});
        }
        if (content_.Set(std::move(rows), label_, extras_)) {
            generation_ = model_.Generation(); panel_.Request(true);
            repeat_ = DpadRepeat{}; touch_ = {}; confirm_ = confirm;
        }
    }
    if (!wanted_) panel_.Request(false);
    if (!input_enabled) { touch_ = {}; repeat_ = {}; }
    touch_.Step(x, y, input_enabled && touching && wanted_ && !changed && !stopping_);
    content_.Input(touch_);
    if (panel_.Visible() && wanted_ && !changed && select_ >= 0) { content_.Select(select_); select_ = -1; }
    // 出入りのアニメの途中は、十字も A も受けない（触れるのはゲームの側で止める）。
    if (input_enabled && panel_.Visible() && wanted_ && !changed && !stopping_ && !content_.InputLocked()) {
        const int move = repeat_.Step(dirs, now, content_.VisibleRows());
        if (move) content_.Select(std::max(0, content_.Selected()) + move);
        if (confirm_with_a_ && confirm && !confirm_) {
            // チャットの上では A をゲームへ渡さないので、行の決定のアニメもこちらで通す。
            if (panel_.Top()) { const int picked = content_.Confirm(); if (picked >= 0) decision_ = picked; }
            else decision_ = content_.Selected();
        }
        const int picked = content_.TakeDecision(); if (picked >= 0) decision_ = picked;
    } else repeat_.Step(0, now, 6);
    confirm_ = confirm;
    selected_ = panel_.Visible() && wanted_ && !changed ? content_.Selected() : -1;
    panel_.Step(lease);
    if (!input_enabled) content_.TakeDecision();
    if (!wanted_ && panel_.Drained()) { model_.Close(); generation_ = 0; label_.clear(); }
    mutex_.Unlock();
}
}
