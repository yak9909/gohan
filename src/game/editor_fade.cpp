#include "game/editor_fade.hpp"
#include "game/hook_batch.hpp"
#include "game/indoor_module.hpp"
#include <CTRPluginFramework.hpp>
#include <cstddef>
#include <memory>
#include <new>

namespace gohan::game::editor_fade {
namespace {
using namespace generated;
static_assert(offsetof(SsysMaLayoutNode, record_dirty) == 285 && offsetof(NwLytPane, global_alpha) == 181);
// 画面の本体の中の Layout: 台紙、範囲選択、チップ（使っている物だけ）。
constexpr unsigned Board = 664, Range = 128200 + 36, Chips = 1176, ChipBytes = 1120, ChipCount = 112, ChipLayout = 36, ChipInUse = 1117;
constexpr unsigned InnerLayout = 16;  // 描く関数が受け取るのは Layout の内側
constexpr unsigned MaxPanes = 4096, MaxDepth = 64;
struct Saved { std::uint8_t *address; std::uint8_t value; };

bool wired = false, drawing = false;
std::uintptr_t editor = 0;
SsysMaLayoutNode *tabs = nullptr;
std::uint8_t alpha = 255;
std::unique_ptr<Saved[]> saved; // 薄くしている間だけ持つ
unsigned count = 0;

// 画面の本体が、まだ控えた時の物か。閉じた後の番地へは触らない。
bool EditorValid() { return editor && indoor_module::Editor() == editor; }
void Redraw(std::uintptr_t layout) { reinterpret_cast<SsysMaLayoutNode *>(layout)->record_dirty = 1; }
// 描画の記録は使い回されるので、濃さを変えたら録り直させる。
void RedrawAll() {
    if (tabs) tabs->record_dirty = 1;
    if (!EditorValid()) return;
    Redraw(editor + Board);
    Redraw(editor + Range);
    for (unsigned i = 0; i < ChipCount; ++i) {
        const auto chip = editor + Chips + ChipBytes * i;
        if (*reinterpret_cast<const std::uint8_t *>(chip + ChipInUse)) Redraw(chip + ChipLayout);
    }
}
bool Target(const void *inner) {
    if (alpha == 255 || !saved) return false;
    const auto layout = reinterpret_cast<std::uintptr_t>(inner) - InnerLayout;
    if (tabs && layout == reinterpret_cast<std::uintptr_t>(tabs)) return true;
    const auto first = editor + Chips + ChipLayout;
    const bool ours = editor && (layout == editor + Board || layout == editor + Range ||
                                 (layout >= first && layout - first < ChipCount * ChipBytes && (layout - first) % ChipBytes == 0));
    return ours && EditorValid();
}
bool Dim(NwLytPane *pane, unsigned depth) {
    if (!pane) return true;
    if (depth >= MaxDepth || count == MaxPanes) return false;
    saved[count++] = {&pane->global_alpha, pane->global_alpha};
    pane->global_alpha = std::uint8_t(unsigned(pane->global_alpha) * alpha / 255u);
    constexpr auto Link = offsetof(NwLytPane, sibling_link);
    for (auto *link = pane->children.next; link != &pane->children; link = link->next)
        if (!Dim(reinterpret_cast<NwLytPane *>(reinterpret_cast<std::uint8_t *>(link) - Link), depth + 1)) return false;
    return true;
}
void Restore() {
    while (count) {
        --count;
        *saved[count].address = saved[count].value;
    }
}
__attribute__((noinline)) unsigned *Draw(NwLytDrawContext *context, void *inner, NwLytDrawInfo *info) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (!inner || drawing || !Target(inner)) return hook.OriginalFunction<unsigned *>(context, inner, info);
    drawing = true;
    auto *root = *reinterpret_cast<NwLytPane **>(static_cast<std::uint8_t *>(inner) + 16);
    if (!Dim(root, 0)) Restore(); // 木が大きすぎる時は、そのまま描く
    auto *result = hook.OriginalFunction<unsigned *>(context, inner, info);
    Restore();
    drawing = false;
    return result;
}
const HookSpec hooks[] = {
    {{EditorFadeDraw_addr, EditorFadeDraw_len, EditorFadeDraw_crc32}, reinterpret_cast<std::uintptr_t>(Draw), HookKind::Mitm},
};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    const auto result = batch.Wire();
    wired = result == Result::Ok;
    return result;
}
void Set(std::uintptr_t next_editor, SsysMaLayoutNode *next_tabs, std::uint8_t next_alpha) {
    if (!wired) return;
    if (next_alpha != 255 && !saved) {
        saved.reset(new (std::nothrow) Saved[MaxPanes]);
        if (!saved) next_alpha = 255; // 控えを持てなければ薄くしない
    }
    if (editor == next_editor && tabs == next_tabs && alpha == next_alpha) return;
    if (alpha != 255) RedrawAll();
    editor = next_editor;
    tabs = next_tabs;
    alpha = next_alpha;
    RedrawAll();
    if (alpha == 255) saved.reset();
}
void Clear() {
    if (alpha != 255) RedrawAll();
    editor = 0;
    tabs = nullptr;
    alpha = 255;
    saved.reset();
}
void Shutdown() {
    Clear();
    batch.Shutdown();
    wired = false;
}
} // namespace gohan::game::editor_fade
