#include "menu/engine.hpp"

// 構築・結び付け・照会・フォルダの移動と選択。
namespace gohan::menu {
namespace { Engine *settings_engine = nullptr; }
void SetSettingsEngine(Engine *engine) { settings_engine = engine; }
bool ReadSetting(u16 item, s32 &value) { return settings_engine && settings_engine->ReadSetting(item, value); }
bool WriteSetting(u16 item, s32 value) { return settings_engine && settings_engine->WriteSetting(item, value); }
bool Ask(const Question &question) { return settings_engine && settings_engine->Ask(question); }
void CancelAsk() { if (settings_engine) settings_engine->CancelAsk(); }
bool Asking(void (*answer)(bool)) { return settings_engine && settings_engine->Asking(answer); }
void CancelAskFor(void (*answer)(bool)) { if (settings_engine) settings_engine->CancelAskFor(answer); }
bool ItemOn(u16 item, bool &fixed) {
    if (!settings_engine || settings_engine->Def(item).behavior != Behavior::State) return false;
    fixed = settings_engine->State(item).fixed;
    return settings_engine->Applied(item) != 0;
}
bool Engine::ReadSetting(u16 item, s32 &value) const {
    if (!Has(item) || defs_[item].behavior != Behavior::Value || defs_[item].source != Source::Setting) return false;
    value = state_[item].applied;
    return true;
}
// メニューで値を変えて決めた時と同じ経路（編集値 → 適用。覚える項目なら版が進んで保存される）。
bool Engine::WriteSetting(u16 item, s32 value) {
    if (!Has(item) || defs_[item].behavior != Behavior::Value || defs_[item].source != Source::Setting) return false;
    if (NormalizeValue(defs_[item], value) != value || !SetValue(item, value)) return false;
    return state_[item].applied == value || Commit(item, 0);
}
Engine::Engine(const ItemDef *defs, std::size_t count)
    : defs_(defs), count_(count < core::limits::MenuItems ? count : core::limits::MenuItems) {
    for (std::size_t i = 0; i < count_; ++i) {
        ItemState &st = state_[i];
        const ItemDef &d = defs_[i];
        st.value = st.applied = d.def;
        st.hotkey = st.applied_hotkey = d.hotkey;
        // ゲームから読む項目は、読めるまで編集できない。
        st.available = d.source != Source::Game;
    }
    stack_[0] = kNoItem;
    selection_[0] = kNoItem;
}

bool Engine::Bind(const Bound &bound) {
    if (bound.item >= count_ || is_bound_[bound.item]) return false;
    const ItemDef &d = defs_[bound.item];
    if (bound.behavior != d.behavior || bound.source != d.source) return false;
    bound_[bound.item] = bound;
    is_bound_[bound.item] = true;
    state_[bound.item].seen = EffectOn(bound.item); // 結び付けただけでは通知しない
    return true;
}

bool Engine::BindAll(const Bound *bounds, std::size_t count) {
    bool ok = true;
    for (std::size_t i = 0; i < count; ++i) ok = Bind(bounds[i]) && ok;
    return ok;
}

void Engine::Emit(const Notice &notice) {
    if (sink_.emit) sink_.emit(sink_.user, notice);
}

// 値（編集値と適用値）を持つ項目か。実行（その場）と画面は値を持たない。
bool Engine::HasValue(u16 item) const {
    const ItemDef &d = defs_[item];
    if (d.control == Control::Folder || d.behavior == Behavior::Mode) return false;
    if (d.control == Control::Action) return d.menu == MenuKind::OnApply;
    return true;
}

bool Engine::CondHolds(const Cond &cond) const {
    if (cond.item == kNoItem || cond.op == CondOp::None || cond.item >= count_) return true;
    const s32 lhs = state_[cond.item].value;
    switch (cond.op) {
    case CondOp::Eq: return lhs == cond.rhs;
    case CondOp::Ne: return lhs != cond.rhs;
    case CondOp::Lt: return lhs < cond.rhs;
    case CondOp::Le: return lhs <= cond.rhs;
    case CondOp::Gt: return lhs > cond.rhs;
    case CondOp::Ge: return lhs >= cond.rhs;
    case CondOp::None: break;
    }
    return true;
}

bool Engine::Hidden(u16 item) const {
    for (u16 i = item; i != kNoItem && i < count_; i = defs_[i].parent)
        if (defs_[i].dev && !dev_visible_) return true;
    return false;
}

// 灰色（カーソルは置ける）。ゲームの値を読めない、または有効の条件が成り立たない。
bool Engine::Disabled(u16 item) const {
    if (item == kFavoritesFolder) return false;
    if (!Has(item)) return true;
    if (ListOf(item) != ListKind::None) return ListCount(item) == 0; // 仮のフォルダは 0 件の時は灰色で入れない
    const ItemDef &d = defs_[item];
    if (d.source == Source::Game && !state_[item].available) return true;
    return !CondHolds(d.cond);
}

bool Engine::Dirty(u16 item) const {
    if (!Has(item) || defs_[item].control == Control::Folder) return false;
    const ItemState &st = state_[item];
    return (HasValue(item) && st.value != st.applied) || st.hotkey != st.applied_hotkey;
}

// 適用できる（隠れても灰色でもない）適用待ちの数。
std::size_t Engine::DirtyCount() const {
    std::size_t n = 0;
    for (u16 i = 0; i < count_; ++i)
        if (Dirty(i) && !Hidden(i) && !Disabled(i)) ++n;
    return n;
}

bool Engine::EffectOn(u16 item) const {
    if (!Has(item) || defs_[item].behavior != Behavior::State) return false;
    if (is_bound_[item] && bound_[item].patch.is_active) return bound_[item].patch.is_active();
    return state_[item].effect;
}

const ItemDef &Engine::Def(u16 item) const {
    static const ItemDef favorites = [] {
        ItemDef d{};
        d.key = ""; d.label = "お気に入り"; d.desc = "お気に入りに追加した項目を並べます。中の行の R で、外す・並べ替えができます。";
        d.control = Control::Folder;
        d.parent = d.first_child = d.next = kNoItem;
        return d;
    }();
    return item == kFavoritesFolder ? favorites : defs_[item];
}

const ItemState &Engine::State(u16 item) const {
    static const ItemState empty{};
    return item == kFavoritesFolder ? empty : state_[item];
}

ListKind Engine::ListOf(u16 folder) const {
    if (folder == kFavoritesFolder) return ListKind::Favorites;
    return Has(folder) ? defs_[folder].list : ListKind::None;
}

std::size_t Engine::ListCount(u16 folder) const {
    switch (ListOf(folder)) {
    case ListKind::Fixed: return fixed_count_;
    case ListKind::Favorites: return favorite_count_;
    case ListKind::None: break;
    }
    return 0;
}

// 設定画面の中で、仮のフォルダ（固定中の項目・お気に入り）の外の行。その下の仮のフォルダの中は一覧と同じ扱い。
bool Engine::InSettingsRows() const {
    if (!in_settings_) return false;
    return depth_ == 0 || ListOf(stack_[1]) == ListKind::None;
}

// 0 件の仮のフォルダも選べる（灰色で入れないだけ）。
bool Engine::CanSelect(u16 item) const { return ListOf(item) != ListKind::None || !Disabled(item); }

u16 Engine::FirstChild(u16 folder) const {
    switch (ListOf(folder)) {
    case ListKind::Favorites: return favorite_count_ ? favorites_[0] : kNoItem;
    case ListKind::Fixed: return fixed_count_ ? fixed_order_[0] : kNoItem;
    case ListKind::None: break;
    }
    if (folder == kNoItem) {
        if (FirstVisible(kFavoritesFolder) != kNoItem) return kFavoritesFolder;
        return count_ ? 0 : kNoItem;
    }
    return Has(folder) ? defs_[folder].first_child : kNoItem;
}

u16 Engine::NextChild(u16 folder, u16 item) const {
    switch (ListOf(folder)) {
    case ListKind::Favorites:
        for (std::size_t n = 0; n + 1 < favorite_count_; ++n)
            if (favorites_[n] == item) return favorites_[n + 1];
        return kNoItem;
    case ListKind::Fixed:
        for (std::size_t n = 0; n + 1 < fixed_count_; ++n)
            if (fixed_order_[n] == item) return fixed_order_[n + 1];
        return kNoItem;
    case ListKind::None: break;
    }
    if (folder == kNoItem && item == kFavoritesFolder) return count_ ? 0 : kNoItem;
    return Has(item) ? defs_[item].next : kNoItem;
}

std::size_t Engine::Children(u16 folder, u16 *out, std::size_t capacity) const {
    std::size_t n = 0;
    if (!out) return 0;
    for (u16 i = FirstVisible(folder); i != kNoItem && n < capacity; i = NextVisible(folder, i)) out[n++] = i;
    return n;
}

u16 Engine::FirstVisible(u16 folder) const {
    u16 i = FirstChild(folder);
    while (i != kNoItem && Hidden(i)) i = NextChild(folder, i);
    return i;
}

u16 Engine::NextVisible(u16 folder, u16 item) const {
    u16 i = NextChild(folder, item);
    while (i != kNoItem && Hidden(i)) i = NextChild(folder, i);
    return i;
}

bool Engine::IsChild(u16 folder, u16 item) const {
    for (u16 i = FirstVisible(folder); i != kNoItem; i = NextVisible(folder, i))
        if (i == item) return true;
    return false;
}

u16 Engine::PrevVisible(u16 item) const {
    u16 previous = kNoItem;
    for (u16 i = FirstVisible(Folder()); i != kNoItem && i != item; i = NextVisible(i)) previous = i;
    return previous;
}

void Engine::Move(int direction, bool wrap) {
    const u16 current = Selected();
    if (current == kNoItem) return;
    u16 target = direction > 0 ? NextVisible(current) : PrevVisible(current);
    if (target == kNoItem) {
        if (!wrap) return;
        target = FirstVisible(Folder());
        if (direction < 0)
            for (u16 i = target; i != kNoItem; i = NextVisible(i)) target = i;
    }
    selection_[depth_] = target;
}

// ゲームの現在値を読む。読めなければ編集できなくする。値の固定中は固定した値を見せ続ける。
bool Engine::ReadGame(u16 item) {
    ItemState &st = state_[item];
    s32 value = 0;
    const bool ok = is_bound_[item] && bound_[item].game.read && bound_[item].game.read(&value);
    st.available = ok;
    if (ok) st.value = st.applied = st.fixed ? st.fixed_value : value;
    return ok;
}

// 開いたその時に 1 回だけ読む（開いている間は同期しない）。
void Engine::ReadGameValues() {
    for (u16 i = 0; i < count_; ++i)
        if (defs_[i].source == Source::Game) ReadGame(i);
}

// フォルダの経路を上から検査し、選択は次の有効な兄弟、無ければ手前の兄弟へ寄せる。
// 全て灰色なら先頭の見える行に置く。空になったフォルダからは親へ戻る。
void Engine::RestorePosition() {
    for (std::size_t level = 1; level <= depth_; ++level) {
        const u16 folder = stack_[level];
        if ((folder != kFavoritesFolder && !Has(folder)) || Def(folder).control != Control::Folder || !IsChild(stack_[level - 1], folder) ||
            Hidden(folder) || Disabled(folder) || FirstVisible(folder) == kNoItem) {
            depth_ = level - 1;
            break;
        }
    }
    for (std::size_t level = 0; level <= depth_; ++level) {
        const u16 selected = selection_[level];
        if (IsChild(stack_[level], selected) && CanSelect(selected)) continue;
        u16 first = kNoItem, previous = kNoItem, next = kNoItem;
        bool found = false;
        for (u16 item = FirstChild(stack_[level]); item != kNoItem; item = NextChild(stack_[level], item)) {
            if (item == selected) { found = true; continue; }
            if (Hidden(item) || !CanSelect(item)) continue;
            if (first == kNoItem) first = item;
            if (!found) previous = item;
            else if (next == kNoItem) next = item;
        }
        const u16 target = found ? (next != kNoItem ? next : previous) : first;
        selection_[level] = target != kNoItem ? target : FirstVisible(stack_[level]);
    }
}

void Engine::Open(u32 now) {
    (void)now;
    visible_ = true;
    ui_ = UiRequest{};
    hold_active_ = false;
    ReadGameValues(); // 開いたその時に 1 回だけ読む（開いている間は同期しない）
    RestorePosition();
}

bool Engine::RequestClose(u32 now) {
    (void)now;
    if (dialog_ != DialogKind::None) return false;
    ui_ = UiRequest{};
    hold_active_ = false;
    if (DirtyCount() > 0) {
        OpenDialog(DialogKind::Close, kNoItem);
        return false;
    }
    Hide(now);
    return true;
}

void Engine::OpenHosted(u32 now) {
    (void)now;
    hosted_ = true;
    ui_ = UiRequest{};
    hold_active_ = false;
    ReadGameValues(); // 一覧を開く時と同じく、開いたその時に 1 回だけ読む
}

bool Engine::CloseHosted(u32 now) {
    (void)now;
    if (dialog_ != DialogKind::None) return false;
    ui_ = UiRequest{};
    if (DirtyCount() > 0) {
        OpenDialog(DialogKind::Close, kNoItem); // 一覧を閉じる時と同じ確認。適用すると Hide で閉じる
        return false;
    }
    hosted_ = false;
    return true;
}

// メニューを閉じる。設定画面の中で閉じた時は、次に開く時に一覧の元の位置から始める（11 節の決定 F）。
void Engine::Hide(u32 now) {
    if (in_settings_) LeaveSettings(now);
    visible_ = false;
    hosted_ = false;
}

bool Engine::Select(u16 item) {
    if (!visible_ || dialog_ != DialogKind::None || ui_.kind != UiKind::None) return false;
    if (!IsChild(Folder(), item)) return false;
    selection_[depth_] = item;
    return true;
}

// B は 1 段戻る。一番上では閉じる（設定画面の一番上では一覧へ戻り、メニューは閉じない）。
void Engine::Back(u32 now) {
    if (depth_ > 0) {
        --depth_;
        return;
    }
    if (in_settings_) {
        LeaveSettings(now);
        return;
    }
    RequestClose(now);
}

void Engine::Activate(u16 item, u32 now) {
    if ((!visible_ && !hosted_) || dialog_ != DialogKind::None || ui_.kind != UiKind::None) return;
    if (item != kFavoritesFolder && (!Has(item) || Hidden(item))) return;
    const ItemDef &d = Def(item);
    if (d.control == Control::Folder) {
        if (depth_ + 1 >= timing::kMaxDepth) return;
        if (ListOf(item) != ListKind::None && ListCount(item) == 0) return; // 空の仮のフォルダには入らない
        ++depth_;
        stack_[depth_] = item;
        selection_[depth_] = FirstVisible(item);
        return;
    }
    if (Disabled(item)) return;
    ItemState &st = state_[item];
    switch (d.control) {
    case Control::Toggle: SetValue(item, st.value ? 0 : 1); break; // 設定の値は適用待ちを経ない（SetValue が適用する）
    case Control::Action:
        if (d.behavior == Behavior::Mode) {
            ToggleMode(item, now);
        } else if (d.menu == MenuKind::OnApply) {
            st.value = st.value ? 0 : 1; // 予約。適用で実行する
        } else if (item == settings_.erase) {
            // 保存を全て消す: 既定の答えはキャンセル（確認の文言は専用）。
            OpenDialog(DialogKind::Erase, item);
            dialog_yes_ = false;
        } else if (d.confirm == Confirm::Menu) {
            OpenDialog(DialogKind::Action, item);
        } else if (d.input != InputKind::None) {
            ui_ = UiRequest{UiKind::TriggerInput, item};
        } else {
            RunTrigger(item, 0, now);
        }
        break;
    case Control::Number: ui_ = UiRequest{UiKind::Number, item}; break;
    case Control::Slider: ui_ = UiRequest{UiKind::Slider, item}; break;
    case Control::Select: ui_ = UiRequest{UiKind::List, item}; break;
    case Control::Multiselect: ui_ = UiRequest{UiKind::CheckList, item}; break;
    case Control::Key: ui_ = UiRequest{UiKind::Key, item}; break;
    case Control::Folder: break;
    }
}

// 左右キー。数値は step ずつ、選択は 1 つずつ（端で止まる）。
void Engine::Adjust(u16 item, int direction) {
    if (!Has(item) || Disabled(item)) return;
    const ItemDef &d = defs_[item];
    const ItemState &st = state_[item];
    if (d.control == Control::Number || d.control == Control::Slider)
        SetValue(item, st.value + direction * d.step);
    else if (d.control == Control::Select)
        SetValue(item, st.value + direction);
}
} // namespace gohan::menu
