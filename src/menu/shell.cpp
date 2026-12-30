#include "menu/shell.hpp"
#include "game/frame_timing.hpp"
#include "menu/layout.hpp"

namespace gohan::menu {
Shell::Shell(Engine &engine, ShellConfig config) : engine_(engine), config_(config) {
    engine_.SetNoticeSink({&Shell::OnNotice, this});
}

void Shell::OnNotice(void *self, const Notice &notice) {
    Shell *shell = static_cast<Shell *>(self);
    shell->notices_.Add(notice, shell->now_);
}

void Shell::Toggle(u32 now) {
    if (Modal()) return;
    if (engine_.Visible()) engine_.RequestClose(now);
    else engine_.Open(now);
}

void Shell::Step(u32 now, const Input &sensed, bool toggle) {
    const game::frame_timing::Scope watch(game::frame_timing::Stage::Update);
    now_ = now;
    // 離したボタンは無視をやめる。無視している間は、押されていない物として扱う。
    ignored_ = static_cast<u16>(ignored_ & sensed.held);
    Input input = sensed;
    input.held = static_cast<u16>(sensed.held & ~ignored_);
    const u16 pressed = static_cast<u16>(input.held & ~prev_held_);
    // Select 単独で開閉する（Up を押している時は CTRPF のメニューのために残す。Up は無視中でも押されている物として見る）。
    if (toggle || ((pressed & key::Select) != 0 && (sensed.held & key::Up) == 0)) Toggle(now);

    const u16 selected = engine_.Selected();
    const bool folder = selected == kNoItem || engine_.Def(selected).control == Control::Folder;
    const bool entry_before = entry_.Active();
    const bool list_before = list_.Open();
    const DialogView before = ViewOf(engine_);
    // 開閉のボタンはエンジンに渡さない（ホットキーにも使えない）。
    const u16 engine_keys = static_cast<u16>(input.held & ~key::Select);
    engine_.LegacyInput(now, engine_keys);
    engine_.Update(now, engine_keys);
    // 設定画面の要求は、一覧の START でエンジンが出す。受けて設定画面の根へ入る（要求はそこで消える）。
    // R の操作のリストと並べ替えは要求を受けて開き、閉じるまでエンジンが要求を持つ（開いている間は一覧に入力を渡さない）。
    const auto request = engine_.Ui().kind;
    if (request == UiKind::Settings) engine_.OpenSettings(now);
    if (request == UiKind::Actions && !list_.Open()) list_.Begin(engine_, input.held, now);
    list_.Step(engine_, now, input.held);
    // 並べ替えは R の操作のリストの A で要求されるので、リストの処理の後に受け取る（同じフレームで始める）。
    if (engine_.Ui().kind == UiKind::Reorder && !reorder_.Open()) reorder_.Begin(engine_, input.held, now);
    reorder_.Step(engine_, now, input.held);
    // 確認が閉じたら、決定した答えと操作案内を写しに残して退場させる。
    // 選んだ状態を選択の動きの時間だけ見せてから、確認の出入りと同じ時間で消す。
    if (!defer_ && before.kind != DialogKind::None && engine_.Dialog() == DialogKind::None) {
        closing_ = before;
        closing_.yes = engine_.DialogYes();
        dialog_close_ = motion::Tween{1.0f, 0.0f, now + timing::kSelectionMoveMs, timing::kDialogMs};
    }
    const UiKind kind = engine_.Ui().kind;
    if (kind != UiKind::None && kind != UiKind::Actions && kind != UiKind::Reorder && (!defer_ || kind == UiKind::Key)) {
        if (!entry_.Active()) entry_.Begin(engine_, input, config_.screen_width, now);
        else if (entry_before) entry_.Step(engine_, now, input, engine_.Visible());
    } else {
        entry_.End(now);
    }
    pad_touch_ = input.touch.down && (pad_touch_ || entry_.Pad().Active());
    // R の操作のリストが開いていた間の A（実行して閉じた A を含む）では、一覧の行を揺らさない。
    if (!Modal() && engine_.Visible() && !list_before) {
        if ((pressed & key::A) != 0 && !folder) panel_.NudgeAction(now);
        if ((pressed & (key::Left | key::Right)) != 0) panel_.NudgeValue(now, (pressed & key::Right) != 0 ? 1 : -1);
    }

    // 退場の途中に新しい確認や入力の枠が出たら、退場の写しは残さない。
    if (Modal()) {
        dialog_close_ = motion::Tween{};
        closing_ = {};
    } else if (engine_.Visible() && dialog_close_.Done(now)) closing_ = {};
    const bool modal = Modal();
    if (modal && !was_modal_) {
        modal_.Jump(0.0f, now);
        modal_.Go(1.0f, now, timing::kDialogMs);
    }
    was_modal_ = modal;
    panel_.Sync(engine_, now, reorder_);
    prev_held_ = input.held;
}

bool Shell::NeedsDraw(u32 now) const {
    return ContentNeedsDraw(now) || notices_.Alive(now);
}

bool Shell::ContentNeedsDraw(u32 now) const {
    return panel_.Visible(now) || panel_.Animating(now) || Modal() || list_.Animating(now) || reorder_.Animating(now) ||
           !modal_.Done(now) || !dialog_close_.Done(now);
}

core::input_block::Claim Shell::InputDemand() const {
    namespace block = core::input_block;
    // 数字のキーボードの間は、下のゲームの画面を触らせない。
    if (entry_.Pad().Active()) return {block::group::Everything, 0};
    return {(engine_.Visible() || Modal() ? block::group::Buttons : 0) | (pad_touch_ ? block::part::Touch : 0), 0};
}

void Shell::Draw(Surface &surface, u32 now) {
    game::frame_timing::Scope watch(game::frame_timing::Stage::Menu);
    panel_.SetRows(layout::RowsFor(surface.TextsLeft()), now);
    const bool modal = Modal();
    panel_.Draw(surface, engine_, now, modal);
    const float menu_amount = panel_.OpenAmount(now);
    const float appear = modal_.At(now);
    // 説明の窓は、入力の枠と R の操作のリストが出ている間は描かない。
    if (!entry_.Active() && !list_.Showing(now)) panel_.DrawDescription(surface, engine_, now);
    // 重なりの順は 一覧 → 説明 → 暗幕 → 下の帯 → 通知 → 確認の窓・入力の枠 → R の操作のリスト（D.12.1・2.4）。
    // 暗幕は今と同じく、説明の上・下の帯と通知の下に敷く（窓だけを通知より上に描く）。
    const bool dialog = !defer_ && engine_.Dialog() != DialogKind::None;
    const bool closing = !defer_ && !dialog_close_.Done(now);
    if (dialog) DrawDialogDim(surface, ViewOf(engine_), appear);
    else if (!entry_.Active() && closing) DrawDialogDim(surface, closing_, dialog_close_.At(now));
    // メニューごと閉じる場合は、確認の退場後に通常の帯のフェードの残りを出さない。
    const bool menu_bar = panel_.BarVisible(now) &&
                          (engine_.Visible() || entry_.Active() || closing_.kind == DialogKind::None);
    if (dialog || closing || menu_bar)
        panel_.DrawBar(surface, engine_, now, dialog || closing, closing ? dialog_close_.At(now) : appear);
    watch.Stop();
    {
        const game::frame_timing::Scope notice_watch(game::frame_timing::Stage::Notice);
        notices_.Draw(surface, now, panel_.Visible(now));
    }
    // 確認の窓と入力の枠は通知より上、R の操作のリストは一番上（D.12.1）。
    const game::frame_timing::Scope rest(game::frame_timing::Stage::Menu);
    if (dialog) DrawDialog(surface, engine_, ViewOf(engine_), menu_amount, appear);
    else if (entry_.Active()) entry_.Draw(surface, menu_amount, appear, engine_.Visible());
    else if (closing) DrawDialog(surface, engine_, closing_, menu_amount, dialog_close_.At(now));
    list_.Draw(surface, now, panel_.SelectedRowY(now));
}
} // namespace gohan::menu
