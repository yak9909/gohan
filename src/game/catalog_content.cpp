#include "game/catalog_content.hpp"
#include "game/catalog_content_selection.hpp"
#include "game/hook_batch.hpp"
#include "game/heap.hpp"
#include "game/romfs.hpp"
#include "game/panel_math.hpp"
#include "game/catalog_layout.hpp"
#include "core/utf.hpp"
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cstdio>
#include <cstring>
namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
CatalogContent *owner = nullptr, *reservation = nullptr;
bool wired = false;
HookBatch *drag_hook = nullptr;
std::u16string Utf(const std::string &s) {
    std::u16string out(s.size() + 1, 0);
    const auto n = core::ToUtf16(s, out.data(), out.size()).written;
    out.resize(n); return out;
}
void DetachNode(SsysMaLayoutNode &node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr) return;
    for (auto *list : {&mgr->top, &mgr->bottom})
        for (auto *p = list->head; p; p = p->next) if (p == &node) {
            if (node.prev) node.prev->next = node.next; else list->head = node.next;
            if (node.next) node.next->prev = node.prev; else list->tail = node.prev;
            node.prev = node.next = nullptr; break;
        }
}
bool BuildData(SsysMaLayoutNode &node, ArcResAccReader &reader, const std::vector<std::uint8_t> &data) {
    unsigned previous = 0;
    CALL(GpuCmd_GetProperty)(519, &previous);
    CALL(GpuCmd_CreateLists)(1, &node.command_list_id);
    CALL(GpuCmd_SelectList)(node.command_list_id);
    node.command_capacity_bytes = 0xB000; node.replay_state_mask = 0; node.replay_option = 1;
    CALL(GpuCmd_AllocateListStorage)(node.command_capacity_bytes, 1);
    CALL(GpuCmd_SelectList)(previous);
    if (!CALL(nwlyt_Layout_Build)(node.unk_D + 3, data.data(), &reader.accessor_vptr)) return false;
    node.vptr->calculate(&node); return true;
}
std::vector<std::uint8_t> ExtraLayout(ArcResAccReader &reader) {
    void *accessor = reader.resource_accessor;
    if (!accessor) return {};
    const auto *vt = *static_cast<const std::uintptr_t *const *>(accessor);
    unsigned bytes = 0;
    using Get = const std::uint8_t *(*)(void *, unsigned, const char *, unsigned *);
    const auto *src = reinterpret_cast<Get>(vt[2])(accessor, 0x626C7974, "ctlg_cntnt_00.bclyt", &bytes);
    if (!src) return {};
    if (!bytes) std::memcpy(&bytes, src + 12, 4);
    return MakeCatalogExtraLayout(src, bytes);
}
}
bool CatalogContent::Wire() {
    static const CodeCheck checks[] = {
#define CHECK(i) {PanelCall##i##_addr, PanelCall##i##_len, PanelCall##i##_crc32}
        CHECK(0), CHECK(1), CHECK(2), CHECK(3), CHECK(4), CHECK(5), CHECK(6),
        CHECK(7), CHECK(8), CHECK(9), CHECK(10), CHECK(11), CHECK(12)
#undef CHECK
    };
    if (!VerifyNative(checks)) return false;
    static const HookSpec spec{{CatalogScrollDrag_addr, CatalogScrollDrag_len, CatalogScrollDrag_crc32},
                               reinterpret_cast<std::uintptr_t>(Drag), HookKind::Mitm};
    static HookBatch hook(NativeHookBackend(), {&spec, 1});
    drag_hook = &hook;
    return wired = hook.Wire() == Result::Ok;
}
void CatalogContent::Shutdown() { wired = false; if (drag_hook) drag_hook->Shutdown(); drag_hook = nullptr; }
bool CatalogContent::Available() { return wired && !reservation && !owner; }
void CatalogContent::Drag(void *scroll) {
    auto *s = static_cast<CommonScrollBar *>(scroll);
    if (!OwnedDrag(s, owner && owner->setup_ ? &owner->list_->scroll_bar : nullptr,
                   s->drag_active, s->drag_blocked_this_frame, s->input_mode)) {
        CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<void>(scroll); return;
    }
    const auto *touch = reinterpret_cast<const AcnlTouchState *>(g_TouchState_addr);
    if (!CALL(Touch_IsDragHoldReady)(touch)) return;
    alignas(8) const AcnlUiPoint2 pixels{float(touch->start_x), float(touch->start_y)};
    alignas(8) AcnlUiPoint2 start{}, now{};
    CALL(Layout_TransformTouchPixelsToLocal)(&s->layout, &pixels, &start);
    CALL(Layout_TransformTouchPixelsToLocal)(&s->layout, CALL(GameInput_GetTouchPixelPosition)(), &now);
    const float point[] = {HalfDrag(start.x, now.x), HalfDrag(start.y, now.y)};
    CALL(CommonScrollBar_ApplyDragPoint)(s, point);
}
bool CatalogContent::Set(std::vector<CatalogRow> rows, std::string label, bool extras) {
    if (!Empty() || rows.size() > 512 || (reservation && reservation != this)) return false;
    if (synchronous_) {
        if (!Available()) return false;
        reservation = this;
    }
    rows_ = std::move(rows); label_ = std::move(label); extras_ = extras; return true;
}
void CatalogContent::SetExtra(int row, const std::string &text) {
    if (row < 0 || unsigned(row) >= rows_.size()) return;
    rows_[row].extra = text;
    if (unsigned(row) < words_.size()) words_[row].extra = Utf(rows_[row].prefix + text); // 毎フレームの ExtraRows が画面へ写す
}
int CatalogContent::BuildItems(InstSelect8 *list) {
    if (!owner || list != owner->list_) return 0;
    list->item_count = int(owner->rows_.size()); return 1;
}
void *CatalogContent::WordAt(InstSelect8 *list, int index) {
    if (!owner || list != owner->list_ || index < 0 || unsigned(index) >= owner->words_.size()) return nullptr;
    return &owner->words_[index].fixed;
}
// 行のボタンの制御（一覧の +0xA00）の +180 が、決定した行の部品。行の部品は 1 つ 224 B で 8 つ並ぶ。
// 行の部品（ボタンの節）: 仮想表の 7 番目が選択の見た目、13 番目がアニメを流す。+112・+152 が選択・決定のアニメ、
// +215 が「選んだ」の終端の色、+217 が選択中の印。
namespace {
constexpr unsigned DecidedNode = 180, RowNodeBytes = 224, RowNodes = 8;
constexpr unsigned NodeSelectAnim = 112, NodeDecideAnim = 152, NodeSelectOk = 215, NodeSelected = 217;
void *&DecidedNodeOf(void *control) {
    return *reinterpret_cast<void **>(static_cast<std::uint8_t *>(control) + DecidedNode);
}
std::uint8_t *SelectedNode(InstSelect8 *list) {
    const int row = list->selected_index - list->scroll_bar.top_row;
    return row >= 0 && unsigned(row) < RowNodes && list->row_nodes
        ? static_cast<std::uint8_t *>(list->row_nodes) + unsigned(row) * RowNodeBytes : nullptr;
}
using PlayAnim = void (*)(void *, void *, int);
PlayAnim PlayOf(std::uint8_t *node) { return reinterpret_cast<PlayAnim>((*reinterpret_cast<std::uintptr_t **>(node))[13]); }
// ゲームの選択の解除（SetSelect の 0）は選択の色だけ戻す。A で残した決定の終端の色もここで外す。
void ClearSelectionVisual(std::uint8_t *node) {
    if (!node) return;
    reinterpret_cast<void (*)(void *, int, int)>((*reinterpret_cast<std::uintptr_t **>(node))[7])(node, 0, 0);
    PlayOf(node)(node, node + NodeSelectAnim, 0);
    PlayOf(node)(node, node + NodeDecideAnim, 0);
}
}
void CatalogContent::SetSelect(InstSelect8 *list, int index, int before) {
    if (!owner || owner->list_ != list) { CALL(InstSelect_SetSelectVisual)(list, index, before); return; }
    // 選択を動かしたら、A で決めた行の決定の状態と、前の行の見た目を外す。
    if (owner->confirmed_node_) {
        CALL(ButtonActionControl_ClearDecided)(list->unk_A00);
        owner->confirmed_node_ = nullptr;
    }
    ClearSelectionVisual(static_cast<std::uint8_t *>(owner->selected_node_));
    CALL(InstSelect_SetSelectVisual)(list, index, before);
    owner->selected_node_ = SelectedNode(list);
}
void CatalogContent::WaitCalc(InstSelect8 *list) {
    if (!owner || owner->list_ != list) { CALL(SelectBase_WaitCalc)(list); return; }
    // ゲームの待機処理は決定の後始末で、同じ行でも選択の色を外す。決定の前の行を覚えておき、処理の後に戻す。
    // A で決めた行は Confirm で通知済みなので、決定のアニメが終わった時に二重に通知しない。
    void *control = list->unk_A00;
    const bool decided = CALL(ButtonActionControl_IsDecided)(control);
    const bool acquired = owner->confirmed_node_ && DecidedNodeOf(control) == owner->confirmed_node_;
    // 決めた行はボタンの制御が持つ番号から出す（アニメの途中に選択が動いても、触れて決めた行を取る）。
    const int value = decided ? list->scroll_bar.top_row + CALL(ButtonActionControl_GetDecidedIndex)(control) : -1;
    // 触れて決まるのは、もう選んである行だけ。ほかの行に触れた 1 回目は選ぶだけ。
    if (decided && !acquired && value >= 0 && unsigned(value) < owner->rows_.size() && value == list->selected_index) owner->decision_ = value;
    CALL(SelectBase_WaitCalc)(list);
    if (decided) owner->confirmed_node_ = nullptr;
    const int selected = list->selected_index;
    auto *node = SelectedNode(list);
    const bool changed = owner->selected_node_ != node;
    if (changed) ClearSelectionVisual(static_cast<std::uint8_t *>(owner->selected_node_));
    owner->selected_node_ = node;
    if (selected < 0 || unsigned(selected) >= owner->rows_.size() || !node) return;
    if (decided || changed) {
        // 触れて選んだ時の終端とは色が違う。ゲームの選択の移動と同じ「選んだ」の色にそろえる。
        node[NodeSelectOk] = 1;
        PlayOf(node)(node, node + NodeSelectAnim, 1);
        PlayOf(node)(node, node + NodeDecideAnim, 1);
    }
    node[NodeSelected] = 1;
}
bool CatalogContent::InputLocked() const {
    // 枠か一覧のアニメの途中と、隠している間は、行の操作を受けない。
    return !setup_ || !shown_ || !motion_.Done() || list_->animation_active;
}
int CatalogContent::Confirm() {
    if (InputLocked() || list_->input_disabled || !list_->row_nodes) return -1;
    const int selected = list_->selected_index, row = selected - list_->scroll_bar.top_row;
    if (selected < 0 || unsigned(selected) >= rows_.size() || row < 0 || unsigned(row) >= RowNodes) return -1;
    void *control = list_->unk_A00;
    void *node = static_cast<std::uint8_t *>(list_->row_nodes) + unsigned(row) * RowNodeBytes;
    if (confirmed_node_) CALL(ButtonActionControl_ClearDecided)(control);
    DecidedNodeOf(control) = node;
    // 行のアニメを始めるだけでは完了が来ない。ボタンの制御の決定の状態を通して、行を元の色へ戻す。
    CALL(ButtonActionControl_Decide)(control);
    confirmed_node_ = node;
    return selected;
}
PanelBuild CatalogContent::Build() {
    if (reservation && reservation != this) return PanelBuild::Failed;
    if (synchronous_ && !arc_.Ready()) {
        // 純正DARCを同期で読み、読込係からこのオブジェクトへ後から書かれないようにする。
        const auto data = romfs::ReadAll("Layout/catalog/catalogue.arc", 256 * 1024);
        if (!data || data.size < 28 || std::memcmp(data.data.get(), "darc", 4) ||
            !arc_.Copy(data.data.get(), data.size)) return PanelBuild::Failed;
    }
    if (!synchronous_ && !arc_.LoadStep("Layout/catalog/catalogue.arc")) return PanelBuild::Pending;
    if (!frame_.Ready()) {
        if (!frame_.Build(arc_, "ctlg_list.bclyt", 0x8000) ||
            !motion_.Load(frame_, arc_, "ctlg_list_in.bclan", "ctlg_list_out.bclan")) return PanelBuild::Failed;
        CALL(UiAnim_Ctor)(&kind_); kind_made_ = true;
        if (!CALL(UiAnim_Load)(&kind_, "ctlg_list_kind.bclan", arc_.Reader())) return PanelBuild::Failed;
        CALL(Layout_BindAnim)(frame_.Node(), &kind_);
        CALL(UiAnim_SetFrame)(&kind_, reinterpret_cast<const float *>(kCatalogListKindFrameTable_addr)[6]);
        frame_.Node()->vptr->calculate(frame_.Node());
        CALL(Layout_UnbindAnim)(frame_.Node(), &kind_);
    }
    if (!list_) {
        if (owner && owner != this) return PanelBuild::Failed;
        auto *alloc = *reinterpret_cast<g_UiLayoutAllocator_t *>(g_UiLayoutAllocator_addr);
        if (!alloc || !alloc->heap || !heap::Measure(heap::Kind::Layout).Allows(65536, 8192))
            return PanelBuild::Pending;
        words_.resize(rows_.size());
        auto *message = *reinterpret_cast<vc_DATAPOINTER_t *>(vc_DATAPOINTER_addr);
        for (unsigned i = 0; i < rows_.size(); ++i) {
            auto &w = words_[i]; CALL(script_WordFix38_Ctor)(&w.fixed);
            w.text = Utf(rows_[i].text);
            core::ToUtf16(rows_[i].text, reinterpret_cast<char16_t *>(w.fixed.text), 38);
            w.extra = Utf(rows_[i].prefix + rows_[i].extra);
            if (message && rows_[i].message && !label_.empty())
                CALL(vc_NPC_2_SETUP)(message, &w.fixed, label_.c_str(), rows_[i].message - 1);
        }
        void *mem = CALL(Heap_Alloc)(sizeof(InstSelect8), alloc->heap, 4);
        if (!mem) return PanelBuild::Failed;
        list_ = CALL(InstSelect8_Ctor)(static_cast<InstSelect8 *>(mem)); owner = this;
        const auto *base = reinterpret_cast<const std::uintptr_t *>(InstSelect_8_vtable);
        if (!table_.Install(reinterpret_cast<std::uintptr_t *>(&list_->vptr), base) ||
            !table_.Set(13, reinterpret_cast<std::uintptr_t>(BuildItems)) ||
            !table_.Set(16, reinterpret_cast<std::uintptr_t>(SetSelect)) ||
            !table_.Set(24, reinterpret_cast<std::uintptr_t>(WaitCalc)) ||
            !table_.Set(25, reinterpret_cast<std::uintptr_t>(WordAt)) || !table_.Activate()) return PanelBuild::Failed;
        list_->text_capacity = 128;
        if (extras_) {
            layout_data_ = ExtraLayout(*arc_.Reader());
            if (layout_data_.empty() || !BuildData(list_->layout, *arc_.Reader(), layout_data_)) return PanelBuild::Failed;
        }
    }
    if (!setup_) {
        auto *alloc = *reinterpret_cast<g_UiLayoutAllocator_t *>(g_UiLayoutAllocator_addr);
        if (!CALL(SelectBase_SetupStep)(list_, arc_.Reader(), alloc->heap)) return PanelBuild::Pending;
        setup_ = true;
        auto *pane = frame_.Find("N_scrl_pos_00");
        if (!pane) return PanelBuild::Failed;
        CALL(CommonScrollBar_AttachTo)(&list_->scroll_bar, pane);
        if (extras_) for (unsigned i = 0; i < 8; ++i) {
            char name[16]; auto &e = extra_[i];
            std::snprintf(name, sizeof(name), "T_itm_%02u", i);
            e.name = CALL(SsysMaLayoutNode_FindTextBox)(&list_->layout, name);
            std::snprintf(name, sizeof(name), "T_id_%02u", i);
            e.box = CALL(SsysMaLayoutNode_FindTextBox)(&list_->layout, name);
            if (!e.name || !e.box) return PanelBuild::Failed;
            CALL(nwlyt_TextBox_AllocStringBuffer_0)(e.box, 128, e.box->batch ? e.box->batch->flags : 0);
            e.x = e.box->pane.translate[0]; e.y = e.box->pane.translate[1];
            e.name_x = e.name->pane.translate[0]; e.name_y = e.name->pane.translate[1];
        }
    }
    return PanelBuild::Ready;
}
void CatalogContent::Show(bool shown) {
    if (!setup_ || (started_ && shown == shown_)) return;
    auto &from = shown ? list_->leave_anim : list_->enter_anim;
    auto &to = shown ? list_->enter_anim : list_->leave_anim;
    const float total = from.total_frames - 1;
    const float progress = started_ && total > 0 ? std::clamp(from.cur_time / total, 0.0f, 1.0f) : 1;
    if (started_) CALL(Layout_UnbindAnim)(&list_->layout, &from);
    if (shown) CALL(SelectBase_StartEnter)(list_); else CALL(SelectBase_StartLeave)(list_);
    if (started_) CALL(UiAnim_SetFrame)(&to, (1 - progress) * std::max(to.total_frames - 1, 0.0f));
    motion_.Show(shown); shown_ = shown; started_ = true;
}
void CatalogContent::ExtraRows() {
    if (!extras_) return;
    for (unsigned i = 0; i < 8; ++i) {
        auto &e = extra_[i]; if (!e.box || !e.name) continue;
        const int index = list_->scroll_bar.top_row + int(i);
        const std::u16string empty;
        const auto &text = index >= 0 && unsigned(index) < words_.size() ? words_[index].extra : empty;
        CALL(nwlyt_TextBox_SetString)(e.box, reinterpret_cast<const std::uint16_t *>(text.c_str()), 0, text.size());
        lyt::MirrorPane(e.name, e.box);
        lyt::SetPosition(&e.box->pane, e.x + e.name->pane.translate[0] - e.name_x,
                         e.y + e.name->pane.translate[1] - e.name_y);
        lyt::SetSize(&e.box->pane, 47, e.name->pane.height);
        e.box->font_width = e.name->font_width * 0.65f;
        e.box->font_height = e.name->font_height * 0.65f; e.box->dirty |= 1;
    }
}
void CatalogContent::Update() {
    if (!setup_) return;
    // 行のボタンの入力の止めの欄は毎フレーム自分で書く（ゲームは書かない）。
    list_->input_disabled = InputLocked() ? 1 : 0;
    NativeInputInjection inject;
    if (inject.Begin(touch_)) CALL(SelectBase_Update)(list_);
    motion_.Step(); ExtraRows();
}
bool CatalogContent::Finished() const {
    return !setup_ || (!list_->animation_active && motion_.Done());
}
void CatalogContent::Draw() {
    if (!setup_) return;
    if (front_) {
        // チャットの上に重ねる時は、下画面に登録する部品を全部一番後ろ（＝一番前に描く）へ入れる。
        // 登録は優先度の昇順で、同じ値は登録した順。チャットの窓とキーボードより後に登録されても前に出る。
        constexpr std::uint8_t Front = 0xFF;
        frame_.Node()->priority = Front;
        list_->layout.priority = Front;
        list_->scroll_bar.layout.priority = Front;
    }
    frame_.Commit(); // 毎フレーム計算し、子に付けたつまみの位置を反映する。
    CALL(SelectBase_Draw)(list_);
}
void CatalogContent::Detach() {
    frame_.Detach();
    if (list_) { DetachNode(list_->layout); DetachNode(list_->scroll_bar.layout); }
}
void CatalogContent::Reset() {
    Detach();
    if (list_) {
        // 片付けの中で差し替えた関数が呼ばれても、壊した行の部品に触れないよう先に手放す。
        selected_node_ = confirmed_node_ = nullptr;
        if (setup_) CALL(SelectBase_Finalize)(list_);
        table_.Restore();
        const auto *vt = static_cast<const std::uintptr_t *>(list_->vptr);
        reinterpret_cast<void (*)(void *)>(vt[1])(list_); list_ = nullptr;
    }
    if (owner == this) owner = nullptr;
    if (reservation == this) reservation = nullptr;
    motion_.Reset();
    if (kind_made_) CALL(UiAnim_Dtor)(&kind_);
    frame_.Reset(); arc_.Reset();
    std::vector<Word>().swap(words_); std::vector<CatalogRow>().swap(rows_);
    std::vector<std::uint8_t>().swap(layout_data_); std::string().swap(label_);
    for (auto &e : extra_) e = {};
    setup_ = kind_made_ = started_ = shown_ = false; decision_ = -1; confirmed_node_ = selected_node_ = nullptr;
}
void CatalogContent::AbandonStopped() {
    Detach();
    table_.Restore();
    if (owner == this) owner = nullptr;
    if (reservation == this) reservation = nullptr;
}
int CatalogContent::Selected() const { return list_ && setup_ ? list_->selected_index : 0; }
int CatalogContent::VisibleRows() const {
    return list_ && setup_ ? std::clamp(int(rows_.size()) - list_->scroll_bar.max_top_row, 1, 8) : 6;
}
void CatalogContent::Select(int index) {
    if (!setup_ || rows_.empty()) return;
    SelectCatalogRow(int(rows_.size()), list_->selected_index, index, [this](int next, int before) {
        int top = list_->scroll_bar.top_row;
        if (next < top) top = next; else if (next >= top + VisibleRows()) top = next - VisibleRows() + 1;
        CALL(CommonScrollBar_SetPos)(&list_->scroll_bar, top);
        SetSelect(list_, next, before);
    }, [] {
        // 一覧の行フォーカス音。生成された列挙には値がないため、ここで型を合わせる。
        constexpr auto list_active = static_cast<AcnlCatalogSoundId_F015>(0x010003B0);
        CALL(Game_PlaySound)(list_active);
    });
}
void CatalogContent::Place(int index) {
    if (!setup_ || rows_.empty()) return;
    index = std::clamp(index, 0, int(rows_.size()) - 1);
    const int top = list_->scroll_bar.top_row;
    if (index < top || index >= top + VisibleRows())
        CALL(CommonScrollBar_SetPos)(&list_->scroll_bar, std::min(index, std::max(0, int(list_->scroll_bar.max_top_row))));
    SetSelect(list_, index, list_->selected_index);
}
int CatalogContent::TakeDecision() { const int value = decision_; decision_ = -1; return value; }
#undef CALL
}
