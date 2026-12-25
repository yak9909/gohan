#include "ui/lists/catalog_list.hpp"
#include "game/chat.hpp"
#include <algorithm>
namespace gohan::ui::lists {
bool CatalogList::Show(std::vector<Row> rows, std::string label, bool extras, bool confirm_with_a, bool over_chat) {
    core::LockGuard lock(mutex_);
    if (stopping_ || rows.empty() || rows.size() > 512) return false;
    // 重ね方は貸し出しを返してからでないと替えられない。
    if (over_chat != panel_.Top() && !panel_.Drained()) return false;
    model_.Set(std::move(rows)); label_ = std::move(label); extras_ = extras; wanted_ = true; decision_ = -1; selected_ = select_ = 0;
    confirm_with_a_ = confirm_with_a; over_chat_ = over_chat;
    return true;
}
bool CatalogList::InUse() { core::LockGuard lock(mutex_); return wanted_ || !panel_.Drained(); }
void CatalogList::Select(int row) { core::LockGuard lock(mutex_); select_ = row; decision_ = -1; }
void CatalogList::SetExtra(int row, const std::string &text) {
    core::LockGuard lock(mutex_);
    // 組み立て済みの一覧が今の行の物でなければ、次に組む時に model_ の文字が使われる。
    if (row >= 0 && model_.SetExtra(std::size_t(row), text) && generation_ == model_.Generation()) content_.SetExtra(row, text);
}
std::uint32_t CatalogList::Generation() { core::LockGuard lock(mutex_); return model_.Generation(); }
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
            touch_ = {}; confirm_ = confirm;
            if (select_ < 0) select_ = selected_; // 同じ一覧の組み直し
        }
    }
    if (!wanted_) panel_.Request(false);
    if (!input_enabled) touch_ = {};
    touch_.Step(x, y, input_enabled && touching && wanted_ && !changed && !stopping_);
    content_.Input(touch_);
    if (panel_.Visible() && wanted_ && !changed && select_ >= 0) {
        content_.Place(select_); select_ = -1;
        content_.TakeDecision(); // 合わせる前に触れて決まった行は捨てる
    }
    // 出入りのアニメの途中は、十字も A も受けない（触れるのはゲームの側で止める）。その間に押した分は捨てるが、
    // 押し続けの時間は数える（受け始めた瞬間に動かない）。
    const int move = repeat_.Step(input_enabled && wanted_ ? dirs : 0, now, content_.VisibleRows());
    if (input_enabled && panel_.Visible() && wanted_ && !changed && !stopping_ && !content_.InputLocked()) {
        // 前のフレームに触れて決まった行を先に取る（この後の十字・A が勝つ）。
        const int touched = content_.TakeDecision(); if (touched >= 0) decision_ = touched;
        if (move) {
            const int before = content_.Selected();
            content_.Select(std::max(0, before) + move);
            if (!confirm_with_a_ && content_.Selected() != before) decision_ = content_.Selected();
        }
        if (confirm_with_a_ && confirm && !confirm_) {
            // チャットの上では A をゲームへ渡さないので、行の決定のアニメもこちらで通す。
            if (panel_.Top()) { const int picked = content_.Confirm(); if (picked >= 0) decision_ = picked; }
            else decision_ = content_.Selected();
        }
    }
    confirm_ = confirm;
    if (panel_.Visible() && wanted_ && !changed && select_ < 0) selected_ = std::max(0, content_.Selected());
    panel_.Step(lease);
    if (!input_enabled) content_.TakeDecision();
    if (!wanted_ && panel_.Drained()) { model_.Close(); generation_ = 0; label_.clear(); }
    mutex_.Unlock();
}
}
