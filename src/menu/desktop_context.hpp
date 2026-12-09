#pragma once
#include "menu/desktop_layout.hpp"
#include "menu/engine.hpp"
#include "menu/surface.hpp"

// デスクトップの右クリック（L）のメニュー（docs/design/desktop.md 第 3.3 節、見本 d3・d3b）。
// 対象は開いた時の {窓, 項目} で固定する。中身は Engine の操作から作り、実行も Engine に頼む。
namespace gohan::menu::desktop {
enum class ContextCommand : std::uint8_t {
    Activate,   // 切り替え・数値を入力・選ぶ・実行（R）
    Apply,      // その項目だけ適用（X）
    Discard,    // 戻す
    EngineAction, // 固定・お気に入り・ホットキー（Engine::RunAction）
    Describe,   // 説明（吹き出しを出す）
    Open,       // フォルダを同じ窓で開く（R）
    OpenNew,    // 別ウィンドウで開く
};
struct ContextEntry {
    ContextCommand command = ContextCommand::Activate;
    ActionKind action = ActionKind::Fix; // EngineAction の時
    const char *label = "";
    const char *hint = "";               // 右端の近道（R・X・Y）
    bool enabled = true;
    bool separator = false;              // この行の上に区切りの線
};
inline constexpr unsigned kContextEntries = 10;
inline constexpr int kContextRow = 15, kContextSeparator = 7, kContextPad = 3;

struct ContextMenu {
    bool open = false;
    u16 window = 0, item = kNoItem;
    Rect rect{};
    ContextEntry entries[kContextEntries]{};
    unsigned count = 0;
    // 行の上端（rect.y からの距離）。
    int EntryTop(unsigned index) const;
    // (x, y) の行。区切り・外は -1。
    int EntryAt(int x, int y) const;
};
// 項目（フォルダかどうかで中身が変わる）の中身を作る。
void BuildContext(ContextMenu &menu, const Engine &engine, u16 window, u16 item);
// 大きさを測り、カーソルの右下に置く。画面とタスクバーを避けて左・上へずらす。
void PlaceContext(ContextMenu &menu, const Surface &surface, int x, int y);
} // namespace gohan::menu::desktop
