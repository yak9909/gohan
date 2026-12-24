#include "menu/engine.hpp"
#include "core/format.hpp"

// 効果・実行・画面・ホットキーの発火・毎フレームの処理・排他。
namespace gohan::menu {
// 固定できる物（docs/design/menu-item-actions.md の 3.1）。ゲームの値は lockable、設定の値は次の起動に残せる数値・スライダー・選択・複数選択・
// 値のトグル（persist が真。キーと設定画面の行は除く）、効果のトグルは状態・押下中の全部。
bool Engine::CanFix(u16 item) const {
    if (!Has(item) || InSettingsTree(item)) return false;
    const auto &d = defs_[item];
    if (d.behavior == Behavior::Value) {
        if (d.source == Source::Game) return d.lockable;
        return d.persist && (d.control == Control::Number || d.control == Control::Slider ||
                             d.control == Control::Select || d.control == Control::Multiselect ||
                             d.control == Control::Toggle);
    }
    // 次の起動に残せないトグルも、起動の間だけ固定できる（保存には書かない）。
    return d.control == Control::Toggle &&
           (d.behavior == Behavior::State || d.behavior == Behavior::Hold);
}

// 版の数を増やす変化の対象（覚える物が変わる時）。固定した物・キーの項目・設定画面の行は覚える。
// 固定していない設定の値は覚えない（次の起動では既定に戻るので、保存の中身は変わらない）。
// 「トグルを全て保持」の時は、次の起動に残すトグルの ON を覚える。
bool Engine::RemembersValue(u16 item) const {
    const auto &d = defs_[item];
    if (state_[item].fixed) return true;
    if (!d.persist) return false;
    if (d.control == Control::Key || InSettingsTree(item)) return true;
    return keep_toggles_ && d.control == Control::Toggle && (d.behavior == Behavior::State || d.behavior == Behavior::Hold);
}

// トグルを全て保持。項目の値（設定画面の「トグルを全て保持」）と同じになるように、適用値も合わせる。
void Engine::SetKeepToggles(bool on) {
    if (settings_.keep != kNoItem) state_[settings_.keep].value = state_[settings_.keep].applied = on ? 1 : 0;
    if (keep_toggles_ == on) return;
    keep_toggles_ = on;
    ++revision_;
}

bool Engine::IsFavorite(u16 item) const {
    for (std::size_t n = 0; n < favorite_count_; ++n)
        if (favorites_[n] == item) return true;
    return false;
}

bool Engine::SetFavorite(u16 item, bool on) {
    if (!Has(item) || InSettingsTree(item)) return false;
    if (IsFavorite(item) == on) return true;
    if (on) {
        favorites_[favorite_count_++] = item;
    } else {
        // 消す行の次（末尾なら手前）を、ID の大小によらず選ぶ。一番上のお気に入りと設定画面のお気に入りは同じ。
        for (std::size_t level = 1; level <= depth_; ++level) {
            const u16 list = stack_[level];
            if (!IsFavoritesList(list) || selection_[level] != item) continue;
            u16 target = NextVisible(list, item);
            if (target == kNoItem)
                for (u16 i = FirstVisible(list); i != item && i != kNoItem; i = NextVisible(list, i)) target = i;
            selection_[level] = target;
        }
        std::size_t at = 0;
        while (favorites_[at] != item) ++at;
        for (; at + 1 < favorite_count_; ++at) favorites_[at] = favorites_[at + 1];
        --favorite_count_;
    }
    ++revision_;
    // 設定画面のお気に入りで最後の 1 件を外したら、親へ戻り「お気に入り」の行を選ぶ（一番上は RestorePosition が寄せる）。
    LeaveEmptyList(Folder());
    RestorePosition();
    Notice notice;
    NoticeItemAction(notice, on ? "お気に入りに追加" : "お気に入りから外す", defs_[item].label);
    Emit(notice);
    return true;
}

bool Engine::SetFavoriteOrder(const u16 *items, std::size_t count) {
    if (count != favorite_count_ || (count && !items)) return false;
    bool changed = false;
    for (std::size_t n = 0; n < count; ++n) {
        if (!IsFavorite(items[n])) return false;
        for (std::size_t p = 0; p < n; ++p)
            if (items[p] == items[n]) return false;
        changed = changed || items[n] != favorites_[n];
    }
    if (!changed) return true;
    for (std::size_t n = 0; n < count; ++n) favorites_[n] = items[n];
    ++revision_;
    return true;
}

// 固定の並べ替えの決定（M2）。SetFavoriteOrder と同じ検査。固定の並びは保存の固定の記録の順になるので、形式は変わらない。
bool Engine::SetFixedOrder(const u16 *items, std::size_t count) {
    if (count != fixed_count_ || (count && !items)) return false;
    bool changed = false;
    for (std::size_t n = 0; n < count; ++n) {
        if (!Has(items[n]) || !state_[items[n]].fixed) return false;
        for (std::size_t p = 0; p < n; ++p)
            if (items[p] == items[n]) return false;
        changed = changed || items[n] != fixed_order_[n];
    }
    if (!changed) return true;
    for (std::size_t n = 0; n < count; ++n) fixed_order_[n] = items[n];
    ++revision_;
    return true;
}

std::size_t Engine::Actions(u16 item, ItemAction *out) const {
    // 設定画面の行は、R の操作のリスト・固定・お気に入り・ホットキーの対象にしない。
    if (!Has(item) || Hidden(item) || InSettingsTree(item)) return 0;
    const auto &d = defs_[item];
    const auto &st = state_[item];
    std::size_t n = 0;
    const auto add = [&](ActionKind kind, const char *label, bool disabled) {
        if (out) out[n] = {kind, label, disabled};
        ++n;
    };
    if (CanFix(item)) {
        const char *label = st.fixed ? "固定を外す" : d.control == Control::Toggle ?
            (st.value ? "ONで固定" : "OFFで固定") : "値を固定";
        add(st.fixed ? ActionKind::Unfix : ActionKind::Fix, label, !st.fixed && Disabled(item));
    }
    add(IsFavorite(item) ? ActionKind::RemoveFavorite : ActionKind::AddFavorite,
        IsFavorite(item) ? "お気に入りから外す" : "お気に入りに追加", false);
    // 並べ替えは、お気に入りの中（一番上も設定画面も）と、設定画面の固定中の項目の中で、2 件以上ある時だけ（M2）。
    // 普通の一覧の固定中の行には出さない（並ぶ位置はお気に入りの中と同じ。お気に入りの操作の次）。
    const u16 list = Folder();
    const ListKind kind = ListOf(list);
    const bool member = kind == ListKind::Favorites ? IsFavorite(item) : kind == ListKind::Fixed && st.fixed;
    const u16 first = member ? FirstVisible(list) : kNoItem;
    if (first != kNoItem && NextVisible(list, first) != kNoItem) add(ActionKind::Reorder, "並べ替え", false);
    if (d.control != Control::Folder && d.control != Control::Key) {
        add(ActionKind::SetHotkey, st.hotkey ? "ホットキーを変更" : "ホットキーを設定", Disabled(item));
        if (st.hotkey) add(ActionKind::RemoveHotkey, "ホットキーを外す", Disabled(item));
    }
    return n;
}

bool Engine::OpenHotkey(u16 item) {
    if (!visible_ || dialog_ != DialogKind::None || ui_.kind != UiKind::None ||
        !Has(item) || Hidden(item) || Disabled(item) || InSettingsTree(item) ||
        defs_[item].control == Control::Folder) return false;
    ui_ = {UiKind::Key, item};
    return true;
}

bool Engine::OpenActions(u16 item) {
    if (!visible_ || dialog_ != DialogKind::None || ui_.kind != UiKind::None || !Actions(item, nullptr)) return false;
    ui_ = {UiKind::Actions, item};
    return true;
}

bool Engine::RunAction(u16 item, ActionKind kind, u32 now) {
    ItemAction actions[kMaxActions];
    const auto count = Actions(item, actions);
    bool allowed = false;
    for (std::size_t n = 0; n < count; ++n)
        if (actions[n].kind == kind && !actions[n].disabled) allowed = true;
    if (!allowed) return false;
    ui_ = {};
    switch (kind) {
    case ActionKind::Fix: return SetFixed(item, true, now);
    // 固定中の項目の一覧で外すと、行が消えるので選択を動かす（お気に入りと同じ動き）。
    case ActionKind::Unfix:
        if (IsFixedList(Folder()) && Selected() == item) return RemoveFixedRow(item, now);
        return SetFixed(item, false, now);
    case ActionKind::AddFavorite: return SetFavorite(item, true);
    case ActionKind::RemoveFavorite: return SetFavorite(item, false);
    case ActionKind::Reorder: ui_ = {UiKind::Reorder, item}; return true;
    case ActionKind::SetHotkey: ui_ = {UiKind::Key, item}; return true;
    case ActionKind::RemoveHotkey: return SetHotkey(item, 0);
    }
    return false;
}

// 効果を入れる・外す。すでにその状態なら何もしない。
Result Engine::SetEffect(u16 item, bool on) {
    if (EffectOn(item) == on) return Result::Ok;
    Result result = Result::Ok;
    if (is_bound_[item] && bound_[item].patch.set) result = bound_[item].patch.set(on);
    if (result == Result::Ok) {
        state_[item].effect = on;
    } else {
        Notice notice;
        NoticeFailed(notice, defs_[item].label, result);
        Emit(notice);
    }
    return result;
}

// 効果が、メニューの操作でなく外れた（機能が自分でやめた・入れられなかった）。項目も OFF にする。
// 残しておくと、次の操作が「OFF にする」になる。ホットキーの待機と固定は、効果が外れていても ON のまま。
void Engine::TurnedOff(u16 item) {
    ItemState &st = state_[item];
    if (st.applied == 0 || st.applied_hotkey != 0 || st.fixed || st.restore_wait) return;
    if (RemembersValue(item)) ++revision_;
    st.value = st.applied = 0;
}

// 効果が、メニューの操作でなく入った（機能が自分で始めた）。項目も ON にする。残しておくと、次の操作が「ON にする」になる。
void Engine::TurnedOn(u16 item) {
    ItemState &st = state_[item];
    if (st.applied != 0 || st.value != 0 || st.applied_hotkey != 0 || st.fixed || st.restore_wait) return;
    if (RemembersValue(item)) ++revision_;
    st.value = st.applied = 1;
}

// 同じ group の別の項目を止める（状態は項目も効果も OFF、画面は閉じる）。
void Engine::Deactivate(u16 item, u32 now) {
    (void)now;
    ItemState &st = state_[item];
    if (defs_[item].behavior == Behavior::State) {
        if (st.applied != 0 && RemembersValue(item)) ++revision_;
        st.value = st.applied = 0;
        if (st.fixed) st.fixed_value = 0;
        SetEffect(item, false);
        if (st.fixed) st.seen = EffectOn(item);
    } else if (defs_[item].behavior == Behavior::Mode && st.mode_active) {
        st.mode_active = false;
        if (is_bound_[item] && bound_[item].mode.close) bound_[item].mode.close();
    }
}

void Engine::DeactivateGroup(u16 item, u32 now) {
    const u16 group = defs_[item].group;
    if (group == 0) return;
    for (u16 i = 0; i < count_; ++i)
        if (i != item && defs_[i].group == group) Deactivate(i, now);
}

void Engine::RunTrigger(u16 item, u32 input, u32 now) {
    const ItemDef &d = defs_[item];
    ItemState &st = state_[item];
    Result result = Result::Failed;
    if (is_bound_[item]) {
        const Trigger &t = bound_[item].trigger;
        if (d.input != InputKind::None) {
            if (t.run_with) result = t.run_with(input);
        } else if (t.run) {
            result = t.run();
        }
    }
    if (result == Result::Told) return;
    Notice notice;
    if (result == Result::Ok) {
        st.feedback = true; // 数フレームの間「OK」を見せる
        st.feedback_until = now + timing::kFeedbackMs;
        NoticeExecuted(notice, d.label);
    } else {
        NoticeFailed(notice, d.label, result);
    }
    Emit(notice);
}

// 画面（mode）。起動中ならもう一度で閉じる。開く前に同じ group の別の画面を閉じる。
void Engine::ToggleMode(u16 item, u32 now) {
    ItemState &st = state_[item];
    if (st.mode_active) {
        Deactivate(item, now);
        return;
    }
    DeactivateGroup(item, now);
    Result result = Result::Failed;
    if (is_bound_[item] && bound_[item].mode.open) result = bound_[item].mode.open();
    if (result == Result::Ok) {
        st.mode_active = true;
        return;
    }
    Notice notice;
    NoticeFailed(notice, defs_[item].label, result);
    Emit(notice);
}
void Engine::OpenMode(u16 item, u32 now) {
    if (item < count_ && defs_[item].behavior == Behavior::Mode && !state_[item].mode_active) ToggleMode(item, now);
}

void Engine::OpenDialog(DialogKind kind, u16 item) {
    dialog_ = kind;
    dialog_item_ = item;
    dialog_yes_ = true;
    hold_active_ = false;
}
bool Engine::Ask(const Question &question) {
    if (dialog_ != DialogKind::None || ui_.kind != UiKind::None) return false;
    ask_ = question;
    core::TextWriter(ask_text_, sizeof(ask_text_)).Append(question.text);
    OpenDialog(DialogKind::Ask, kNoItem);
    dialog_yes_ = false;
    return true;
}
void Engine::CancelAsk() {
    if (dialog_ == DialogKind::Ask) dialog_ = DialogKind::None;
}

// ホットキーを押した瞬間。メニューを開いている間は呼ばれない。
void Engine::Fire(u16 item, u32 now) {
    if (Hidden(item) || Disabled(item)) return;
    const ItemDef &d = defs_[item];
    ItemState &st = state_[item];
    switch (d.behavior) {
    case Behavior::State:
        // 項目が OFF なら何もしない。ON なら効果だけを反転する（項目の ON/OFF は変えない）。
        if (st.applied == 0) return;
        if (!EffectOn(item)) DeactivateGroup(item, now);
        SetEffect(item, !EffectOn(item));
        return;
    case Behavior::Hold: return; // 押している間の処理は Tick が見る
    case Behavior::Trigger:
        // トグルの実行（単発実行型）は有効の間だけ。実行（action）はいつでも。
        if (d.control == Control::Toggle && st.applied == 0) return;
        if (d.input != InputKind::None) {
            ui_ = UiRequest{UiKind::TriggerInput, item};
        } else if (d.confirm == Confirm::Hotkey) {
            OpenDialog(DialogKind::Action, item);
        } else {
            RunTrigger(item, 0, now);
        }
        return;
    case Behavior::Mode: ToggleMode(item, now); return;
    case Behavior::Value:
        if (d.source == Source::Game && !ReadGame(item)) return;
        switch (d.control) {
        case Control::Number: ui_ = UiRequest{UiKind::Number, item}; break;
        case Control::Slider: ui_ = UiRequest{UiKind::Slider, item}; break;
        case Control::Select: ui_ = UiRequest{UiKind::List, item}; break;
        case Control::Multiselect: ui_ = UiRequest{UiKind::CheckList, item}; break;
        default: break;
        }
        return;
    case Behavior::None: return;
    }
}

// 効果の変化を観測して通知する。原因（メニュー・ホットキー・機能）を問わず、本当に変わった時だけ出す。
void Engine::Poll() {
    for (u16 i = 0; i < count_; ++i) {
        if (defs_[i].behavior != Behavior::State) continue;
        ItemState &st = state_[i];
        const bool on = EffectOn(i);
        if (on == st.seen) continue;
        // メニューとホットキーで変えた時は effect も変わっている。入れたままになっていれば、機能が自分で外した。
        const bool stopped = !on && st.effect;
        st.seen = st.effect = on;
        if (on) TurnedOn(i); else TurnedOff(i);
        Notice notice;
        if (stopped) {
            const auto why = is_bound_[i] ? bound_[i].patch.why_off : nullptr;
            NoticeStopped(notice, defs_[i].label, why ? why() : nullptr, st.applied != 0);
        } else {
            NoticeEffect(notice, defs_[i].label, on);
        }
        Emit(notice);
    }
}

void Engine::Update(u32 now, u16 held) {
    Tick(now, held);
}

void Engine::Tick(u32 now, u16 held) {
    const bool blocked = visible_ || hosted_ || dialog_ != DialogKind::None || ui_.kind != UiKind::None;
    for (u16 i = 0; i < count_; ++i) {
        const ItemDef &d = defs_[i];
        ItemState &st = state_[i];
        if (d.behavior == Behavior::Hold && st.applied != 0) {
            // 押している間だけ動く。メニューを開いている間は自動的に止まる。
            const u16 mask = st.applied_hotkey;
            st.hold_active = !blocked && (mask ? (held & mask) == mask : d.hold_without_hotkey);
            if (is_bound_[i]) StepHold(bound_[i].hold, st.hold_active, mask);
        } else if (d.behavior == Behavior::Mode && st.mode_active && is_bound_[i] && bound_[i].mode.step) {
            if (!bound_[i].mode.step()) st.mode_active = false; // 機能が自分で閉じた
        }
        if (st.feedback && static_cast<s32>(now - st.feedback_until) >= 0) st.feedback = false;
    }
    DriveFixed();
    NotifyRestore();
    Poll();
}
} // namespace gohan::menu
