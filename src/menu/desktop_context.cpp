#include "menu/desktop_context.hpp"
#include <algorithm>

namespace gohan::menu::desktop {
namespace {
// 通常の決定（R）の動詞。種類ごとに替える。
const char *ActivateLabel(Control control) {
    switch (control) {
    case Control::Toggle: return "切り替え";
    case Control::Number: case Control::Slider: return "数値を入力";
    case Control::Select: case Control::Multiselect: return "選ぶ";
    case Control::Action: return "実行";
    case Control::Key: return "ボタンを割り当て";
    default: return "開く";
    }
}
} // namespace

int ContextMenu::EntryTop(unsigned index) const {
    // 区切りはその行の上に kContextSeparator の空きを取る。
    int y = kContextPad;
    for (unsigned i = 0; i <= index && i < count; ++i) {
        if (entries[i].separator) y += kContextSeparator;
        if (i < index) y += kContextRow;
    }
    return y;
}

int ContextMenu::EntryAt(int x, int y) const {
    if (!open || !rect.Contains(x, y)) return -1;
    for (unsigned i = 0; i < count; ++i) {
        const int top = rect.y + EntryTop(i);
        if (y >= top && y < top + kContextRow) return static_cast<int>(i);
    }
    return -1;
}

void BuildContext(ContextMenu &menu, const Engine &engine, u16 window, u16 item) {
    menu = ContextMenu{};
    menu.window = window;
    menu.item = item;
    const auto add = [&](ContextCommand command, const char *label, const char *hint, bool enabled, bool separator,
                         ActionKind action = ActionKind::Fix) {
        if (menu.count < kContextEntries) menu.entries[menu.count++] = {command, action, label, hint, enabled, separator};
    };
    const ItemDef &d = engine.Def(item);
    const bool disabled = engine.Disabled(item);
    if (d.control == Control::Folder) {
        add(ContextCommand::Open, "開く", "R", true, false);
        add(ContextCommand::OpenNew, "別ウィンドウで開く", "", true, false);
    } else {
        const bool dirty = engine.Dirty(item);
        add(ContextCommand::Activate, ActivateLabel(d.control), "R", !disabled, false);
        add(ContextCommand::Apply, "適用", "X", dirty && !disabled, false);
        add(ContextCommand::Discard, "戻す", "", dirty, false);
    }
    // 固定・お気に入り・ホットキー（並べ替えは窓では扱わない）。
    ItemAction actions[kMaxActions];
    const std::size_t n = engine.Actions(item, actions);
    bool first = true;
    for (std::size_t i = 0; i < n; ++i) {
        if (actions[i].kind == ActionKind::Reorder) continue;
        const char *hint = actions[i].kind == ActionKind::SetHotkey ? "Y" : "";
        add(ContextCommand::EngineAction, actions[i].label, hint, !actions[i].disabled, first, actions[i].kind);
        first = false;
    }
    add(ContextCommand::Describe, "説明", "", d.desc && *d.desc, true);
    menu.open = true;
}

void PlaceContext(ContextMenu &menu, const Surface &surface, int x, int y) {
    int width = 0;
    for (unsigned i = 0; i < menu.count; ++i) {
        const auto &e = menu.entries[i];
        width = std::max(width, surface.Measure(e.label) + (*e.hint ? surface.Measure(e.hint) + 16 : 0));
    }
    width += 24;
    const int height = menu.count ? menu.EntryTop(menu.count - 1) + kContextRow + kContextPad : 0;
    // 右下に出す。画面の右・タスクバーにかかるなら左・上へ出す。
    int left = x + 4, top = y + 2;
    if (left + width > 400) left = std::max(0, x - width - 2);
    if (top + height > kTaskbar.y) top = std::max(0, kTaskbar.y - height);
    menu.rect = {left, top, width, height};
}
} // namespace gohan::menu::desktop
