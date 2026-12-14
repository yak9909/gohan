#include "game/map_mode_list.hpp"
#include <cstring>

namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
template<class T> T &At(void *p, unsigned offset) { return *reinterpret_cast<T *>(static_cast<std::uint8_t *>(p) + offset); }
int I(const void *p) { return int(reinterpret_cast<std::uintptr_t>(p)); }
NwLytPicture *Picture(NwLytPane *p) { return reinterpret_cast<NwLytPicture *>(p); }
void Touched(NwLytPane *p) { p->flags &= ~0x30u; }
// 1 組 = 4 隅の (u, v)（左上・右上・左下・右下）。
void SetTexCoords(NwLytPane *pane, float v0, float v1) {
    auto *pic = Picture(pane);
    auto &q = pic->tex_coords[0].coordinates;
    q[0][0] = 0.0f; q[0][1] = v0; q[1][0] = 1.0f; q[1][1] = v0;
    q[2][0] = 0.0f; q[2][1] = v1; q[3][0] = 1.0f; q[3][1] = v1;
    pic->uv_calculated = 0;
}
void Link(SsysMaLayoutNode *node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr) return;
    for (auto *p = mgr->bottom.head; p; p = p->next) if (p == node) return;
    node->prev = node->next = nullptr;
    CALL(ssys_ma_lyt_LayoutMgr_AddLayout)(mgr, node, 1);
}
void Unlink(SsysMaLayoutNode *node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr) return;
    for (auto *list : {&mgr->top, &mgr->bottom})
        for (auto *p = list->head; p; p = p->next) if (p == node) {
            if (node->prev) node->prev->next = node->next; else list->head = node->next;
            if (node->next) node->next->prev = node->prev; else list->tail = node->prev;
            node->prev = node->next = nullptr;
            return;
        }
}

constexpr const char *ArcPath = "Layout/Menu/map_village.arc";
constexpr unsigned ListNodes = 7;                 // レイアウトの行 B_name_00..06
constexpr int AnimIn = 0, AnimOut = 5;            // list_00_in / list_00_out
constexpr unsigned SelectedRow = 10552;           // 帯を出している行（無ければ −1）
constexpr unsigned ControlFlags = 212, ControlState = 184, ControlStateAdjust = 188;
constexpr unsigned NodeSelected = 215, NodeEnabled = 217, NodeTouchOk = 112, NodeSelectOk = 152;
constexpr unsigned NodePlaySlot = 52, NodeDecideSoundSlot = 56; // 行のボタンの仮想表の位置（アニメを当てる・決定音）
constexpr unsigned RowSaved = 5992, RowStride = 228; // 行の N_icon の保存した位置（選び直しがここへ戻す）
// 見た目（4 行に詰める。3 行分 60 と下の余白 10.5 を詰める）
constexpr float ListX = -214.6f;                  // N_list の x（開いた時は 43）。左の画面外へはみ出させる
constexpr float WinH = 110.5f, WinY = 33.25f;     // W_list_win_00（上端を保って縮める）
constexpr float ProxyX = 16.0f, ProxyY = -2.0f;   // 窓の子の代わりの親 N_icon_06 = 元の窓の位置
constexpr unsigned ProxyRow = 6;
constexpr float MidH = 77.5f, MidY = -37.75f, CapY = -76.5f, MidFullH = 148.0f;
constexpr unsigned NoteCut = 168, NoteLow = 240;  // 紙の上の段 [0,168)、下の段 [240,256)
constexpr float NoteTexH = 256.0f, NoteTopY = 90.0f, NoteLowY = -2.0f;
constexpr std::uint8_t TextPos = 5;               // 横 = 右、縦 = 中央
constexpr float TextW = 36.4f, TextX = 70.8f;     // 文字の欄（長い字はゲームが横を縮めて収める）
constexpr float ListDown = 20.0f;                 // 全体を下げる（下画面の左上の箱の下）
constexpr int RectX0 = 0, RectX1 = 74, RectY0 = 36, RectY1 = 159;
// 行の語（script::WordPtr {仮想表, 文字列, 容量}）。
struct WordPtr { std::uintptr_t vtable; const char16_t *text; std::uint32_t capacity; };
const WordPtr Words[MapModeList::Rows] = {
    {script_WordPtr_vtable, u"配置", 3}, {script_WordPtr_vtable, u"削除", 3},
    {script_WordPtr_vtable, u"選択", 3}, {script_WordPtr_vtable, u"スポイト", 5},
};
const WordPtr EmptyWord = {script_WordPtr_vtable, u"", 1};
}

bool MapModeList::LoadStep() {
    auto *reader = reinterpret_cast<ArcResAccReader *>(holder_);
    if (!holder_made_) { CALL(ArcResAccReader_Ctor)(reader); holder_made_ = true; }
    if (arc_loaded_) return true;
    if (!CALL(ArcResAccReader_LoadArcStep)(reader, ArcPath)) return false;
    // 書体のスロット 0 と 1 を登録（地図の組み立てと同じ。テクスチャの一括登録はしない）。
    auto *fonts = *reinterpret_cast<g_FontMgr_t *>(g_FontMgr_addr);
    for (int k = 0; k < 2; ++k) {
        auto *font = fonts ? CALL(Font_GetLoadedFont)(fonts, k) : nullptr;
        if (!font) { failure_ = "ゲームの書体が取れません"; return false; }
        auto *name = static_cast<const std::uintptr_t *>(CALL(Font_GetNameString)(fonts, k));
        reinterpret_cast<void (*)(const void *)>(reinterpret_cast<const std::uintptr_t *>(name[0])[2])(name); // 終端をそろえる
        CALL(nwlyt_ArcResourceAccessor_RegisterFont)(&reader->accessor_vptr, reinterpret_cast<const char *>(name[1]), font);
    }
    arc_loaded_ = true;
    return true;
}

bool MapModeList::Shape() {
    auto *layout = reinterpret_cast<SsysMaLayoutNode *>(layout_);
    auto find = [&](const char *n) { return CALL(SsysMaLayoutNode_FindPane)(layout, n); };
    auto *win = find("W_list_win_00"), *mid = find("P_list_win_01"), *cap = find("P_list_win_02");
    auto *note = find("P_list_note_00"), *arrow = find("P_list_arrow_00"), *slct = find("N_slct_00");
    auto *right = find("P_list_btn_R"), *left = find("P_list_btn_L"), *nlist = find("N_list");
    if (!win || !mid || !cap || !note || !arrow || !slct || !right || !left || !nlist) return false;
    right->flags &= ~1u; // ページ送り（ボタンの部品は回さないので押せない）
    left->flags &= ~1u;
    // オレンジの中段: 上端を保って縮め、テクスチャは上端側を同じ密度で使う。
    mid->height = MidH; mid->translate[1] = MidY;
    SetTexCoords(mid, 1.0f - MidH / MidFullH, 1.0f);
    Touched(mid);
    cap->translate[1] = CapY; Touched(cap);
    // 紙の上の段。
    note->height = float(NoteCut); note->translate[1] = NoteTopY;
    SetTexCoords(note, 0.0f, float(NoteCut) / NoteTexH);
    Touched(note);
    // 紙の下の段 = 隠された矢印の Picture を借りる（材質を紙の物に差し替え、壊す前に戻す）。
    auto *a = Picture(arrow), *n = Picture(note);
    arrow_ = a; arrow_material_ = a->material;
    a->material = n->material;
    for (unsigned i = 0; i < 4; ++i) a->vertex_colors[i] = n->vertex_colors[i];
    arrow->base_position = std::uint8_t((arrow->base_position & 0xF0u) | (note->base_position & 0x0Fu));
    arrow->scale[0] = arrow->scale[1] = 1.0f;
    arrow->width = note->width; arrow->height = NoteTexH - float(NoteLow);
    arrow->translate[0] = note->translate[0]; arrow->translate[1] = NoteLowY;
    SetTexCoords(arrow, float(NoteLow) / NoteTexH, 1.0f);
    Touched(arrow);
    arrow->flags |= 1u;
    CALL(nwlyt_Pane_RemoveChild)(I(win), I(arrow)); // 紙の直後（選択の帯と行の文字より前）に描く
    CALL(nwlyt_Pane_InsertChild)(I(win), I(slct), I(arrow));
    // 文字は右寄せ（左の画面外へはみ出させるので）。
    char name[] = "T_msg_00";
    for (unsigned i = 0; i < ListNodes; ++i) {
        name[7] = char('0' + i);
        auto *t = reinterpret_cast<NwLytTextBox *>(find(name));
        if (!t) return false;
        t->text_position = TextPos;
        t->dirty |= 1u;
        t->pane.width = TextW; t->pane.translate[0] = TextX;
        Touched(&t->pane);
    }
    nlist->translate[0] = ListX; Touched(nlist);
    // 窓の拡張: 窓の子を代わりの親（使わない行 N_icon_06）へ同じ順で移し、子の無い窓を 4 行分に置く。
    auto *proxy = find("N_icon_06"), *bname = find("B_name_00"), *all = find("N_All");
    if (!proxy || !bname || !all) return false;
    CALL(nwlyt_Pane_RemoveChild)(I(win), I(proxy));
    CALL(nwlyt_Pane_InsertChild)(I(nlist), I(bname), I(proxy)); // N_list の子で窓の直後
    proxy->translate[0] = ProxyX; proxy->translate[1] = ProxyY; Touched(proxy);
    proxy->flags |= 1u;
    // 選び直しは行の N_icon の位置を保存値へ戻すので、代わりの親の保存値も同じ位置に。
    At<float>(list_, RowSaved + RowStride * ProxyRow) = ProxyX;
    At<float>(list_, RowSaved + 4 + RowStride * ProxyRow) = ProxyY;
    At<float>(list_, RowSaved + 8 + RowStride * ProxyRow) = 0.0f;
    for (const char *child : {"P_list_win_00", "P_tag", "P_list_note_00", "P_list_arrow_00", "N_slct_00", "N_icon_00", "N_icon_01",
                              "N_icon_02", "N_icon_03", "N_icon_04", "N_icon_05", "P_list_btn_R", "P_list_btn_L"}) {
        auto *c = find(child);
        if (!c) return false;
        CALL(nwlyt_Pane_RemoveChild)(I(win), I(c));
        CALL(nwlyt_Pane_AppendChild)(I(proxy), I(c));
    }
    win->height = WinH; win->translate[1] = WinY; Touched(win);
    all->translate[1] = -ListDown; Touched(all);
    layout->priority = 2; // 盤面と同じ。盤面とコマの後に登録するので盤面より手前
    return true;
}

bool MapModeList::BuildStep(bool heap_ok, unsigned mode) {
    if (built_) return true;
    auto *list = reinterpret_cast<BsMenuMapList *>(list_);
    switch (step_) {
    case 0:
        if (!heap_ok) { failure_ = "nw::lyt のヒープが足りません"; return false; }
        CALL(ssys_ma_lyt_Layout_Ctor)(reinterpret_cast<SsysMaLayoutNode *>(layout_)); layout_made_ = true;
        CALL(BsMenuMapList_Ctor)(list); list_made_ = true;
        CALL(BsMenuMapList_SetupLayout)(list, I(layout_), I(holder_), 0); // list_00.bclyt とアニメ 6 本
        break;
    case 1: CALL(BsMenuMapList_SetupRows)(list); break;
    case 2: CALL(BsMenuMapList_SetupButtons)(list); break;
    default: {
        // 項目（番号・id・種類・アイコン）→ ページボタン → 行。
        for (unsigned i = 0; i < Rows; ++i) CALL(BsMenuMapList_AddEntry)(list, int(i), int(i), 0, 0);
        CALL(BsMenuMapList_UpdatePageButtons)(list);
        for (unsigned i = 0; i < ListNodes; ++i) {
            if (i < Rows) CALL(BsMenuMapList_SetRow)(list, int(i), int(i), I(&Words[i]), 1);
            else CALL(BsMenuMapList_SetRow)(list, int(i), 27, I(&EmptyWord), 0); // 空の行（項目 27・非表示）
        }
        CALL(BsMenuMapList_OpenFixed)(list);
        // 行の入力を通す。使わない行は押せないように。
        At<std::uint32_t>(RowControl(), ControlFlags) &= ~8u;
        for (unsigned i = Rows; i < ListNodes; ++i) Node(i)[NodeEnabled] = 0;
        if (!Shape()) { failure_ = "list_00 の部品がありません"; return false; }
        for (unsigned i = 0; i < Rows; ++i) CALL(BsMenuMapList_SetRow)(list, int(i), int(i), I(&Words[i]), 1); // 欄の幅を変えたので入れ直す
        touch_ = {};
        CALL(BsMenuMapList_SelectById)(list, 0, int(mode < Rows ? mode : 0));
        CALL(vc_ACSYSTEM_DATA2)(reinterpret_cast<SsysMaLayoutNode *>(layout_));
        built_ = true;
        return true;
    }
    }
    ++step_;
    return false;
}

void MapModeList::Enter() {
    if (!built_) return;
    auto *list = reinterpret_cast<BsMenuMapList *>(list_);
    if (anim_ >= 0) CALL(BsMenuMapList_UnbindAnim)(list, anim_);
    CALL(BsMenuMapList_BindAnim)(list, AnimIn, 0.0f);
    anim_ = AnimIn;
}
void MapModeList::Leave() {
    if (!built_) return;
    auto *list = reinterpret_cast<BsMenuMapList *>(list_);
    if (anim_ >= 0) CALL(BsMenuMapList_UnbindAnim)(list, anim_);
    CALL(BsMenuMapList_BindAnim)(list, AnimOut, 0.0f);
    anim_ = AnimOut;
}

void MapModeList::PlayDecideSound(unsigned row) {
    auto *node = Node(row);
    const auto *vt = *reinterpret_cast<const std::uintptr_t *const *>(node);
    reinterpret_cast<void (*)(void *)>(vt[NodeDecideSoundSlot / 4])(node);
}
// 選んだ行の見た目を戻す（選び直しの末尾と同じ: 選択の印、touch_ok と select_ok を最後のフレームへ）。
void MapModeList::RestoreSelectedLook(unsigned row) {
    auto *node = Node(row);
    node[NodeSelected] = 1;
    const auto *vt = *reinterpret_cast<const std::uintptr_t *const *>(node);
    const auto play = reinterpret_cast<void (*)(void *, void *, int)>(vt[NodePlaySlot / 4]);
    play(node, node + NodeTouchOk, 1);
    play(node, node + NodeSelectOk, std::int8_t(node[NodeSelected]));
}

int MapModeList::Frame(unsigned mode, bool held, int x, int y) {
    if (!built_) return -1;
    auto *list = reinterpret_cast<BsMenuMapList *>(list_);
    if (anim_ >= 0) {
        auto *a = reinterpret_cast<UiAnim *>(list_ + 12 + 40 * unsigned(anim_));
        if (CALL(UiAnim_IsFinished)(a)) { CALL(BsMenuMapList_UnbindAnim)(list, anim_); anim_ = -1; }
        else CALL(UiAnim_Step)(a);
    }
    // 行のボタンの部品を回す間だけ、ゲームのタッチを一覧の指にする（タッチの構造体だけを書いて戻す）。
    touch_.Step(x, y, held);
    void *control = RowControl();
    {
        NativeInputTargets targets;
        targets.touch = GameNativeInputTargets().touch;
        NativeInputInjection inject;
        if (inject.Begin(targets, touch_, 0, 0)) CALL(ButtonActionControl_Update)(control);
    }
    int decided = -1;
    if (CALL(ButtonActionControl_IsDecided)(control)) {
        const int row = CALL(ButtonActionControl_GetDecidedIndex)(control);
        if (row >= 0 && row < int(Rows)) {
            const int before = At<int>(list_, SelectedRow);
            if (before > -1) CALL(BsMenuMapList_SetSelected)(list, before, 0);
            At<std::uint32_t>(control, ControlFlags) &= ~8u;
            CALL(ButtonActionControl_ClearDecided)(control);
            CALL(BsMenuMapList_SetSelected)(list, row, 1);
            decided = row;
        } else CALL(ButtonActionControl_ClearDecided)(control);
    }
    // 選択は解除できない: 指が離れて部品が待ちに戻ったら、モードの行を選んだ見た目に戻す。
    const bool idle = !held && !(At<std::uint32_t>(control, ControlFlags) & 3u) &&
        At<std::uint32_t>(control, ControlState) == ButtonActionControl_StateWait_addr && At<std::uint32_t>(control, ControlStateAdjust) == 0;
    const unsigned want = decided >= 0 ? unsigned(decided) : mode;
    if (idle && want < Rows) {
        if (At<int>(list_, SelectedRow) != int(want)) {
            CALL(BsMenuMapList_SelectById)(list, 0, int(want)); // 十字でモードが変わった（選び直し）
            PlayDecideSound(want);                              // 一覧で選んだ時と同じ音
        } else if (!Node(want)[NodeSelected]) RestoreSelectedLook(want); // 押したまま外へ出して離した
    }
    CALL(vc_ACSYSTEM_DATA2)(reinterpret_cast<SsysMaLayoutNode *>(layout_));
    return decided;
}

void MapModeList::Draw() { if (built_) Link(reinterpret_cast<SsysMaLayoutNode *>(layout_)); }
void MapModeList::Detach() { if (layout_made_) Unlink(reinterpret_cast<SsysMaLayoutNode *>(layout_)); }
bool MapModeList::Contains(int x, int y) const {
    return built_ && anim_ < 0 && x >= RectX0 && x < RectX1 && y >= RectY0 && y < RectY1;
}

void MapModeList::Destroy() {
    Detach();
    if (arrow_) { arrow_->material = arrow_material_; arrow_ = nullptr; arrow_material_ = nullptr; } // 借りた矢印の材質を戻す
    auto *list = reinterpret_cast<BsMenuMapList *>(list_);
    if (list_made_) {
        if (step_ > 0 || built_) CALL(BsMenuMapList_Release)(list); // 一覧の Layout とアイコンのアニメを外し、文字箱を片付ける
        CALL(BsMenuMapList_Dtor)(list);
    }
    if (layout_made_) CALL(ssys_ma_lyt_Layout_Dtor)(reinterpret_cast<SsysMaLayoutNode *>(layout_));
    if (holder_made_) CALL(ArcResAccReader_Dtor)(reinterpret_cast<ArcResAccReader *>(holder_));
    list_made_ = layout_made_ = holder_made_ = arc_loaded_ = built_ = false;
    step_ = 0; anim_ = -1; failure_ = ""; touch_ = {};
}
#undef CALL
} // namespace gohan::game
