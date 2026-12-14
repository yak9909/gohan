#include "game/map_board.hpp"
#include "game/heap.hpp"
#include <cstring>

namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr float Tile = 20.0f;                // 盤面の 1 マス（画素）
constexpr float WallPad = 28.0f;             // 壁の窓 = 部屋 + 28（大きさのアニメのキーの差）
constexpr float KindFrame = 4.0f;            // 大きさのアニメで焼く 8×8（扉の位置だけが違う 3 と 4 のうちゲームが使う物）
constexpr unsigned BoardBytes = 24576, ChipBytes = 1280, GroupBytes = 4096;
constexpr float GroupPad = 10.0f;            // 枠の大きさ = |差| + 10
constexpr unsigned BuildsPerFrame = 8;       // 1 フレームで組むコマ
constexpr std::uint32_t LytReserve = 192 * 1024; // nw::lyt のヒープに残す（ほかの UI の分）
constexpr int MarkRing = 2;                  // 中心から 5×5 の輪郭
// 方眼（128×128 の鏡映し、線はテクセル 7.5 + 20k）。部屋の左端の画素をテクセル 48 に、1 画素 = 1 テクセル。
// 大きさのアニメのフレーム 4 のテクスチャの倍率 1.25・平行移動 0.5 はそのまま、テクスチャ座標を解く。
constexpr float GridTexels = 128.0f, GridFirstTexel = 48.0f, GridScale = 1.25f, GridTrans = 0.5f;
constexpr float AnimTapEnd = 1.0f;           // touch・select の終わり
constexpr unsigned AnimPulseEnd = 3;         // drag・drop2 の終わり（4 フレーム）
constexpr unsigned AnimLoopLength = 40;      // 縞の流れ（loop）の一周
// 範囲の一覧（持ち物の選択窓）。行は 6 つ（6 行目は空）、取消の行は「やめる」。
constexpr unsigned ListRowSlots = 6, ListRowChars = 8;
constexpr int ListCancelRow = MapBoard::RowCancel;
const char16_t *const ListRowText[MapBoard::ListRows] = {u"複製", u"削除", u"埋める", u"移動", u"やめる"};
// 行の決定音（ゲームの選択肢の種類ごとの音から: 複製・消す・決定・決定・やめる）。選ぶたびに音程が上がる決定音は使わない。
constexpr std::uint32_t ListRowSounds[MapBoard::ListRows] = {0x01000395, 0x01000393, 0x0100038E, 0x0100038E, 0x01000392};
// 窓の更新の間だけ、メニューの管理役のボタンの欄（+72 押した瞬間・+80 リピート）にこの値を入れる。
constexpr unsigned MenuPadTrigger = 72, MenuPadRepeat = 80;
constexpr std::uint32_t MenuKeyA = 0x1u | 0x4u, MenuKeyB = 0x2u | 0x8u;
constexpr std::uint32_t MenuKeyUp = 0x400u, MenuKeyDown = 0x800u, MenuKeyLeft = 0x1000u, MenuKeyRight = 0x2000u;
// リピートはゲームの設定と同じ: 十字だけ、押して 20 フレーム目から 5 フレームごと。
constexpr std::uint32_t MenuRepeatMask = 0x77F00u, MenuRepeatDelay = 20, MenuRepeatEvery = 5;
const char *const AnimNames[] = {"cip_01C_02x02_touch.bclan", "cip_01C_02x02_select.bclan", "cip_01C_02x02_drag.bclan",
                                 "cip_01C_02x02_drop2.bclan", "cip_01C_02x02_loop.bclan"};
// コマの色（材質の黒色・白色。R, G, B, A のバイト順）。Item（雑草・クローバー）は元の黄緑のまま。
struct Colours { std::uint8_t black[4], white[4]; };
constexpr Colours ChipColours[MapBoard::Kinds] = {
    {{0, 0, 0, 0}, {0, 0, 0, 0}},                         // Item（塗らない）
    {{0x1C, 0x4F, 0x07, 0x00}, {0x5D, 0xAE, 0x12, 0xFF}}, // Fgobj: 濃い緑
    {{0x5A, 0x5A, 0x55, 0x00}, {0xC0, 0xC0, 0xB8, 0xFF}}, // Rock: 灰色寄りの白
    {{0x8C, 0x3C, 0x64, 0x00}, {0xFF, 0x9C, 0xCC, 0xFF}}, // Flower: ピンク
    {{0x7A, 0x5C, 0x00, 0x00}, {0xF0, 0xC0, 0x00, 0xFF}}, // Yellow: 濃い黄色（アイテム）
    {{0x4A, 0x2C, 0x10, 0x00}, {0xB0, 0x78, 0x40, 0xFF}}, // Buried: 茶色
    {{0x1E, 0x5C, 0x8C, 0x00}, {0x60, 0xB0, 0xE8, 0xFF}}, // Design: 水色
    {{0x7A, 0x3E, 0x10, 0x00}, {0xFF, 0xA0, 0x3C, 0xFF}}, // Building: オレンジ
};
NwLytPicture *Picture(NwLytPane *p) { return reinterpret_cast<NwLytPicture *>(p); }
void SetRotateZ(NwLytPane *p, float degrees) {
    p->rotate[0] = p->rotate[1] = 0.0f; p->rotate[2] = degrees; p->flags &= ~0x30u;
}
// 材質の黒色・白色を書き、GPU へ送り直させる。
void Paint(NwLytMaterial *m, const std::uint8_t (&black)[4], const std::uint8_t (&white)[4]) {
    if (!m) return;
    std::memcpy(&m->colors[0], black, 4);
    std::memcpy(&m->colors[1], white, 4);
    m->flags &= ~4u;
}
bool LytRoom() { return heap::Measure(heap::Kind::Layout).free_bytes >= LytReserve; }
int RoomId() { return CALL(Room_GetCurrentId)(); }
// ゲームの物が持つ Layout を下画面の描画リストへ載せる（載っていれば重ねない）・外す。
void Link(SsysMaLayoutNode *node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr || !node) return;
    for (auto *p = mgr->bottom.head; p; p = p->next) if (p == node) return;
    node->prev = node->next = nullptr;
    CALL(ssys_ma_lyt_LayoutMgr_AddLayout)(mgr, node, 1);
}
void Unlink(SsysMaLayoutNode *node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr || !node) return;
    for (auto *list : {&mgr->top, &mgr->bottom})
        for (auto *p = list->head; p; p = p->next) if (p == node) {
            if (node->prev) node->prev->next = node->next; else list->head = node->next;
            if (node->next) node->next->prev = node->prev; else list->tail = node->prev;
            node->prev = node->next = nullptr;
            return;
        }
}
constexpr unsigned NameLayoutOffset = 624; // 窓の中の Layout
using NameShowFn = void (*)(void *window, void *word, NwLytPane *anchor, const float *offset);
using ItemWordFn = void *(*)(void *buffer, const std::uint32_t *item, void *design_owner);
}

SsysMaLayoutNode *MapBoard::NameLayout() { return reinterpret_cast<SsysMaLayoutNode *>(name_ + NameLayoutOffset); }
// 窓の状態の calc（メンバ関数ポインタ: +12 = 関数か仮想表の位置、+16 = this の調整 × 2 ＋ 仮想の印）。
void MapBoard::NameCalc() {
    if (!name_built_) return;
    auto *window = reinterpret_cast<ItemSelectNameWindow *>(name_);
    std::uintptr_t fn = window->calc_fn;
    const auto adjust = std::uint32_t(window->calc_adj);
    if (!fn && !(adjust & 1u)) return;
    auto *object = name_ + (std::int32_t(adjust) >> 1);
    if (adjust & 1u) fn = *reinterpret_cast<const std::uintptr_t *>(*reinterpret_cast<const std::uintptr_t *>(object) + fn);
    reinterpret_cast<void (*)(void *)>(fn)(object);
}
MapBoard::Chip *MapBoard::ChipAt(int x, int y) {
    for (unsigned k = order_count_; k-- > 0;) { // 後に描いた（上の）物から
        auto *c = order_[k];
        if (c->kind < Building && c->x == x && c->y == y) return c;
    }
    return nullptr;
}
bool MapBoard::ShowNameOn(int x, int y, std::uint32_t value, NwLytPane *anchor, const float (&offset)[3]) {
    auto *c = ChipAt(x, y);
    if (!name_built_ || !c || (value & 0x7FFFu) == 0x7FFEu) { HideName(); return false; }
    const std::uint32_t item = value;
    void *word = reinterpret_cast<ItemWordFn>(ItemName_MakeWordFix_addr)(word_, &item, nullptr);
    reinterpret_cast<NameShowFn>(ItemSelectNameWindow_Show_addr)(name_, word, anchor ? anchor : c->button, offset);
    name_chip_ = c; name_x_ = x; name_y_ = y; name_vx_ = vx_; name_vy_ = vy_;
    return true;
}
bool MapBoard::ShowName(int x, int y, std::uint32_t value) { return ShowNameOn(x, y, value, nullptr, {0, 0, 0}); }
bool MapBoard::ShowNameAtPoint(int x, int y, std::uint32_t value, int px, int py) {
    if (!room_) return false;
    const float offset[3] = {(float(px) - 160.0f) - room_->global_mtx[0][3], (120.0f - float(py)) - room_->global_mtx[1][3], 0.0f};
    return ShowNameOn(x, y, value, room_, offset);
}
void MapBoard::HideName() {
    if (name_built_ && name_chip_) CALL(ItemSelectNameWindow_Hide)(reinterpret_cast<ItemSelectNameWindow *>(name_));
    name_chip_ = nullptr;
    name_x_ = name_y_ = -1;
}
bool MapBoard::NameShown(int &x, int &y) const {
    if (!name_chip_) return false;
    x = name_x_; y = name_y_;
    return true;
}

// ---- 範囲の一覧（ゲームの持ち物の選択窓をそのまま使う。行の選択・音・アニメは窓が持つ）----
bool MapBoard::ListBusy() const {
    if (!list_built_) return false;
    const auto *w = reinterpret_cast<const ItemSelectWindow *>(list_);
    return !(w->calc_fn == ItemSelectWindow_Idle_Calc_addr && w->calc_adj == 0);
}
// 文字箱の書体で文字列の幅を測る（折り返し無し。ゲームの選択肢が行の幅を決める時と同じ）。
float MapBoard::MeasureText(NwLytTextBox *box, const std::uint16_t *text, unsigned length) {
    alignas(8) std::uint8_t bytes[0x74]{};
    auto *writer = reinterpret_cast<NwFontTextWriter *>(bytes);
    CALL(nwfont_TextWriter_Ctor)(writer);
    writer->font = box->font;
    CALL(nwfont_CharWriter_RecomputeScale)(writer, box->font_width, box->font_height);
    writer->line_spacing = box->line_space;
    writer->char_spacing = box->char_space;
    std::uint32_t no_limit = 0x7F7FFFFFu; // 折り返しの幅 = float の最大
    std::memcpy(&writer->width_limit, &no_limit, 4);
    const float w = CALL(nwfont_TextWriter_CalcStringWidth)(writer, text, int(length));
    CALL(nwfont_TextWriter_Dtor)(writer);
    return w;
}
// 開く: 行ごとに文字・幅（文字箱と下線）・決定音を入れ、基準を置き、名前の欄を隠して開く。
bool MapBoard::OpenList(int x, int y) {
    if (!list_built_ || !room_ || ListBusy()) return false;
    HideName();
    auto *w = List();
    static const std::uint16_t empty[1] = {0};
    for (unsigned i = 0; i < ListRowSlots; ++i) {
        auto *row = w->rows[i];
        NwLytTextBox *box; NwLytPane *line;
        std::memcpy(&box, row + 0, 4);
        std::memcpy(&line, row + 4, 4);
        if (i >= ListRows) { CALL(nwlyt_TextBox_SetString)(box, empty, 0, 0); continue; } // 文字が無い行は出ない
        const auto *text = reinterpret_cast<const std::uint16_t *>(ListRowText[i]);
        unsigned n = 0;
        while (text[n]) ++n;
        CALL(nwlyt_TextBox_SetString)(box, text, 0, n);
        const float width = MeasureText(box, text, n);
        box->pane.width = width;
        if (line) line->width = width;
        std::memcpy(row + 8, &ListRowSounds[i], 4);
    }
    // 基準 = マスの中心（大域の位置）、大きさ = 1 マス。
    const float half = float(View) * 0.5f;
    w->pos[0] = room_->global_mtx[0][3] + (float(x - vx_) + 0.5f - half) * Tile;
    w->pos[1] = room_->global_mtx[1][3] - (float(y - vy_) + 0.5f - half) * Tile;
    w->pos[2] = 0.0f;
    const float size = Tile;
    std::memcpy(anchor_pane_ + 72, &size, 4);
    std::memcpy(anchor_pane_ + 76, &size, 4);
    w->base_pane = anchor_pane_;
    CALL(ItemSelectWindow_SetNameVisible)(w, 0);
    w->restore_hand_on_close = 0; // 閉じた後に手のカーソルを出さない
    CALL(ItemSelectWindow_Open)(w, ListCancelRow);
    list_prev_ = 0;
    return true;
}
void MapBoard::CloseList() {
    if (!ListBusy() || List()->calc_fn == ItemSelectWindow_SelectOut_Calc_addr) return;
    CALL(ItemSelectWindow_ChangeState)(List(), ItemSelectWindow_SelectOut_Calc_addr, 0);
}
// 毎フレーム: 窓の更新（状態 → 行のボタン → 計算）。その間だけ A・B・十字をメニューの管理役の欄に入れて戻す。
// 行が決まったら閉じ始め、取消でなければ行を渡す。
void MapBoard::StepList() {
    if (!ListBusy()) return;
    std::uint32_t held = 0;
    if (list_keys_.a) held |= MenuKeyA;
    if (list_keys_.b) held |= MenuKeyB;
    if (list_keys_.up) held |= MenuKeyUp;
    if (list_keys_.down) held |= MenuKeyDown;
    if (list_keys_.left) held |= MenuKeyLeft;
    if (list_keys_.right) held |= MenuKeyRight;
    const std::uint32_t trigger = held & ~list_prev_;
    std::uint32_t repeat = 0;
    for (unsigned i = 0; i < 32; ++i) {
        const std::uint32_t bit = 1u << i;
        if (!(held & bit)) { list_hold_[i] = 0; continue; }
        const std::uint32_t c = list_hold_[i];
        if ((MenuRepeatMask & bit) && (c == MenuRepeatDelay || (c > MenuRepeatDelay && (c - MenuRepeatDelay) % MenuRepeatEvery == 0)))
            repeat |= bit;
        list_hold_[i] = c + 1;
    }
    list_prev_ = held;
    const auto menu = *reinterpret_cast<const std::uintptr_t *>(g_BsMenuMgr_addr);
    const bool inject = menu && (trigger | repeat);
    std::uint32_t old_trigger = 0, old_repeat = 0;
    if (inject) {
        std::memcpy(&old_trigger, reinterpret_cast<void *>(menu + MenuPadTrigger), 4);
        std::memcpy(&old_repeat, reinterpret_cast<void *>(menu + MenuPadRepeat), 4);
        std::memcpy(reinterpret_cast<void *>(menu + MenuPadTrigger), &trigger, 4);
        std::memcpy(reinterpret_cast<void *>(menu + MenuPadRepeat), &repeat, 4);
    }
    CALL(ItemSelectWindow_Update)(List());
    if (inject) {
        std::memcpy(reinterpret_cast<void *>(menu + MenuPadTrigger), &old_trigger, 4);
        std::memcpy(reinterpret_cast<void *>(menu + MenuPadRepeat), &old_repeat, 4);
    }
    auto *w = List();
    if (w->calc_fn == ItemSelectWindow_Decided_Calc_addr && w->calc_adj == 0) {
        const int row = w->result_row;
        const bool cancelled = w->cancelled != 0;
        CALL(ItemSelectWindow_ChangeState)(w, ItemSelectWindow_SelectOut_Calc_addr, 0);
        if (!cancelled && row >= 0 && row < ListRows) list_decided_ = row;
    }
}

bool MapBoard::Expand() {
    const float room = float(View) * Tile, wall = room + WallPad;
    for (const char *name : {"P_Room_00", "P_RoomGrid_00", "N_Sound_00", "B_Room_00"}) {
        auto *p = board_.Find(name);
        if (!p) return false;
        lyt::SetSize(p, room, room);
    }
    for (const char *name : {"W_Wall_00", "N_SoundW_00"}) {
        auto *p = board_.Find(name);
        if (!p) return false;
        lyt::SetSize(p, wall, wall);
    }
    auto *grid = Picture(board_.Find("P_RoomGrid_00"));
    if (!grid->tex_coords || !grid->tex_coord_count) return false;
    const float t0 = GridFirstTexel / GridTexels, t1 = (GridFirstTexel + room) / GridTexels;
    const float c0 = (t0 - 0.5f - GridTrans) / GridScale + 0.5f, c1 = (t1 - 0.5f - GridTrans) / GridScale + 0.5f;
    auto &q = grid->tex_coords[0].coordinates; // 左上・右上・左下・右下の (u, v)
    q[0][0] = c0; q[0][1] = c0; q[1][0] = c1; q[1][1] = c0;
    q[2][0] = c0; q[2][1] = c1; q[3][0] = c1; q[3][1] = c1;
    grid->uv_calculated = 0; // 次の描画で UV を作り直す
    lyt::SetPosition(room_, 0.0f, room_->translate[1]);
    // 地（7×7）を白にし、その上に 地の色 5×5 → 白 3×3 → 地の色 1×1 を重ねる。板は隠した窓・扉の板を使い、
    // 盤面の中心の子として方眼の前へ移す（入れた順に描く）。色は板の材質の黒色・白色を同じ値にして一色にする。
    auto *windows = board_.Find("N_Window_00"), *doors = board_.Find("N_door_00");
    auto *base = Picture(board_.Find("P_Room_00"));
    auto *white = Picture(board_.Find("P_Window_00")), *inner = Picture(board_.Find("P_Window_01"));
    auto *centre = Picture(board_.Find("P_door_00"));
    if (!windows || !doors || !base || !white || !inner || !centre || !base->material) return false;
    std::uint8_t floor[4], blank[4] = {255, 255, 255, 255};
    std::memcpy(floor, &base->material->colors[1], 4); // 地の白色（テクスチャは全部 255 なのでこの色）
    floor[3] = 255;
    Paint(base->material, blank, blank);
    for (auto &c : base->vertex_colors) c = 0xFFFFFFFFu;
    const float sizes[3] = {float(2 * MarkRing + 1) * Tile, float(2 * MarkRing - 1) * Tile, Tile};
    NwLytPicture *const plates[3] = {white, inner, centre};
    NwLytPane *const parents[3] = {windows, windows, doors};
    const std::uint8_t *const colours[3] = {floor, blank, floor};
    for (unsigned k = 0; k < 3; ++k) {
        auto *pl = plates[k];
        if (!pl->material) return false;
        std::uint8_t c[4];
        std::memcpy(c, colours[k], 4);
        Paint(pl->material, c, c);
        for (auto &v : pl->vertex_colors) v = 0xFFFFFFFFu;
        auto &p = pl->pane;
        p.base_position = std::uint8_t((p.base_position & 0xF0u) | 4u);
        p.width = p.height = sizes[k];
        p.scale[0] = p.scale[1] = 1.0f;
        p.translate[0] = p.translate[1] = p.translate[2] = 0.0f;
        SetRotateZ(&p, 0.0f);
        p.flags |= 1u;
        CALL(nwlyt_Pane_RemoveChild)(int(reinterpret_cast<std::uintptr_t>(parents[k])), int(reinterpret_cast<std::uintptr_t>(&p)));
        CALL(nwlyt_Pane_InsertChild)(int(reinterpret_cast<std::uintptr_t>(room_)), int(reinterpret_cast<std::uintptr_t>(&grid->pane)),
                                     int(reinterpret_cast<std::uintptr_t>(&p)));
    }
    return true;
}

bool MapBoard::BuildBoard() {
    if (!LytRoom()) return Fail("nw::lyt のヒープが足りません");
    if (!board_.Build(arc_, "chip_room_00.bclyt", BoardBytes, 2)) return Fail("chip_room_00.bclyt を組めません");
    if (!motion_.Load(board_, arc_, "chip_room_00_in.bclan", "chip_room_00_out.bclan"))
        return Fail("chip_room_00 の部品がありません");
    // 部屋の大きさを 8×8 に焼く（結ぶ → フレーム → 計算 → 外す）。
    UiAnim kind{};
    CALL(UiAnim_Ctor)(&kind);
    const bool loaded = CALL(UiAnim_Load)(&kind, "chip_room_00_kind.bclan", arc_.Reader());
    if (loaded) {
        CALL(Layout_BindAnim)(board_.Node(), &kind);
        CALL(UiAnim_SetFrame)(&kind, KindFrame);
        board_.Node()->vptr->calculate(board_.Node());
        CALL(Layout_UnbindAnim)(board_.Node(), &kind);
    }
    CALL(UiAnim_Dtor)(&kind);
    if (!loaded) return Fail("chip_room_00 の部品がありません");
    // 本体以外は出さない: 扉・窓（壁の飾り）と投函ボタン。
    for (const char *name : {"N_door_00", "N_Window_00", "N_post_00"}) lyt::SetVisible(board_.Find(name), false);
    room_ = board_.Find("N_Room_00");
    if (!room_) return Fail("N_Room_00 がありません");
    if (!Expand()) return Fail("chip_room_00 の部品がありません");
    return true;
}

PanelBuild MapBoard::Build() {
    if (*failure_) return PanelBuild::Failed;
    if (room_id_ < 0) room_id_ = RoomId();
    // 読み込みの途中では壊さない（BottomScreenPanel は Building の間 Reset しない）。
    if (!arc_.LoadStep("Layout/chip/chip.arc")) return PanelBuild::Pending;
    auto *window = reinterpret_cast<ItemSelectNameWindow *>(name_);
    if (!name_made_) { CALL(ItemSelectNameWindow_Ctor)(window); name_made_ = true; }
    if (!name_loaded_) { // itm_slct_win.arc（窓が自分の保持体に読む）
        if (!CALL(ItemSelectNameWindow_LoadArcStep)(window)) return PanelBuild::Pending;
        name_loaded_ = true;
    }
    if (!list_made_) { CALL(ItemSelectWindow_Ctor)(List()); list_made_ = true; }
    if (!list_loaded_) { // 範囲の一覧も、ゲームと同じく窓が自分の保持体に itm_slct_win.arc を読む
        if (!CALL(ItemSelectWindow_LoadArcStep)(List())) return PanelBuild::Pending;
        list_loaded_ = true;
    }
    if (!modes_.LoadStep()) { // map_village.arc
        if (*modes_.Failure()) { failure_ = modes_.Failure(); return PanelBuild::Failed; }
        return PanelBuild::Pending;
    }
    if (!board_.Ready()) return BuildBoard() ? PanelBuild::Pending : PanelBuild::Failed;
    if (!name_built_) {
        CALL(ItemSelectNameWindow_Build)(window, nullptr);
        name_built_ = true;
        return PanelBuild::Pending;
    }
    if (!group_.Ready()) { // 範囲の枠（ゲームの模様替えの範囲選択と同じ cip_group_00）
        if (!group_.Build(arc_, "cip_group_00.bclyt", GroupBytes, 2)) { failure_ = "cip_group_00.bclyt を組めません"; return PanelBuild::Failed; }
        group_win_ = group_.Find("W_Group_00"); group_start_ = group_.Find("P_Start_00"); group_end_ = group_.Find("P_End_00");
        if (!group_win_ || !group_start_ || !group_end_) { failure_ = "cip_group_00 の部品がありません"; return PanelBuild::Failed; }
        return PanelBuild::Pending;
    }
    if (!list_built_) { // 範囲の一覧。行の文字箱に 8 字の器を取る（文字は開くたびに入れる）
        CALL(ItemSelectWindow_Build)(List(), 0);
        list_built_ = true;
        for (unsigned i = 0; i < ListRowSlots; ++i) {
            NwLytTextBox *box;
            std::memcpy(&box, List()->rows[i], 4);
            if (!box) { failure_ = "itm_slct_win の行がありません"; return PanelBuild::Failed; }
            CALL(nwlyt_TextBox_AllocStringBuffer_0)(box, ListRowChars, box->batch ? box->batch->flags : 0);
        }
        return PanelBuild::Pending;
    }
    if (!anims_made_) {
        for (unsigned i = 0; i < Anims; ++i) {
            CALL(UiAnim_Ctor)(&anims_[i]);
            CALL(UiAnim_Load)(&anims_[i], AnimNames[i], arc_.Reader());
        }
        anims_made_ = true;
        chips_.reset(new Chip[MaxChips]);
        return PanelBuild::Pending;
    }
    if (!modes_.BuildStep(LytRoom(), mode_)) { // 1 フレームに 1 段
        if (*modes_.Failure()) { failure_ = modes_.Failure(); return PanelBuild::Failed; }
        return PanelBuild::Pending;
    }
    // 下画面左上の箱（上画面の箱と同じ見た目）。
    if (!label_set_) { label_.Set({{label_text_, 0, false}}, LabelContent::Placement::BottomLeft); label_set_ = true; label_shown_ = label_text_; }
    if (!label_ready_) {
        const auto r = label_.Build();
        if (r == PanelBuild::Failed) { failure_ = "time_bel_win.bclyt を組めません"; return PanelBuild::Failed; }
        if (r == PanelBuild::Pending) return PanelBuild::Pending;
        label_ready_ = true;
    }
    built_ = true;
    return PanelBuild::Ready;
}

void MapBoard::Show(bool shown) {
    if (!built_ || shown == shown_) return;
    shown_ = shown;
    if (!shown) { HideName(); CloseList(); list_keys_ = {}; } // 退場の間に一覧を閉じ終える
    motion_.Show(shown);
    if (shown) modes_.Enter(); else modes_.Leave();
    label_.Show(shown);
}

bool MapBoard::BuildChip(Chip &c, std::uint8_t kind) {
    const char *name = kind >= Building ? "cip_01P_02x02.bclyt" : "cip_01C_02x02.bclyt";
    if (!c.layout.Build(arc_, name, ChipBytes, 2)) return false;
    c.kind = kind; c.look = Plain;
    if (kind != Item && kind < Kinds) {
        auto *pic = Picture(c.layout.Find("P_Btn_00"));
        if (pic) Paint(pic->material, ChipColours[kind].black, ChipColours[kind].white);
    }
    c.all = c.layout.Find("N_All");
    c.rotate = c.layout.Find("N_Rotate_00");
    c.button = c.layout.Find("B_Btn_00");
    return c.all && c.rotate && c.button;
}

void MapBoard::SetChips(std::span<const Want> wants, int vx, int vy, unsigned carry_frames, unsigned drop_frames) {
    want_count_ = 0;
    for (const auto &w : wants) if (want_count_ < MaxChips) wants_[want_count_++] = w;
    vx_ = vx; vy_ = vy;
    carry_frames_ = carry_frames; drop_frames_ = drop_frames;
}

// 欲しいコマに組み立て済みのコマを割り当てる（前のフレームで同じマス・種類を受け持っていた物を優先。足りなければ組む）。
void MapBoard::Assign() {
    for (unsigned i = 0; i < made_; ++i) chips_[i].used = false;
    Chip *assigned[MaxChips]{};
    for (unsigned k = 0; k < want_count_; ++k) {
        const auto &w = wants_[k];
        for (unsigned i = 0; i < made_; ++i) {
            auto &c = chips_[i];
            // 持ち上げたコマは盤面のコマと混ぜない（同じマスでも別に受け持つ）。
            if (c.layout.Ready() && !c.used && c.kind == w.kind && c.x == w.x && c.y == w.y && c.ghost == w.ghost) {
                c.used = true; assigned[k] = &c; break;
            }
        }
    }
    unsigned builds = 0;
    for (unsigned k = 0; k < want_count_; ++k) {
        if (assigned[k]) continue;
        const auto &w = wants_[k];
        for (unsigned i = 0; i < made_ && !assigned[k]; ++i) {
            auto &c = chips_[i];
            if (c.layout.Ready() && !c.used && c.kind == w.kind) { c.used = true; assigned[k] = &c; }
        }
        if (!assigned[k] && builds < BuildsPerFrame && made_ < MaxChips && LytRoom()) {
            auto &c = chips_[made_++]; // 組めなかった枠も数える（毎フレーム組み直さない）
            ++builds;
            if (BuildChip(c, w.kind)) { c.used = true; assigned[k] = &c; }
            else c.layout.Reset();
        }
    }
    // 位置: 盤面の中心 + (マス − 盤面の中央) × 1 マス、y は下へ減る。描く順は 建物 → アイテム → 持ち上げたコマ（一番上）。
    const float ox = room_->global_mtx[0][3], oy = room_->global_mtx[1][3], half = float(View) * 0.5f;
    order_count_ = 0;
    ghost_start_ = 0;
    for (unsigned pass = 0; pass < 3; ++pass) {
        if (pass == 2) ghost_start_ = order_count_;
        for (unsigned k = 0; k < want_count_; ++k) {
            auto *c = assigned[k];
            const auto &w = wants_[k];
            if (!c || (w.ghost ? 2u : w.kind >= Building ? 0u : 1u) != pass) continue;
            c->x = w.x; c->y = w.y; c->ghost = w.ghost;
            const float cx = float(w.x - vx_) + 0.5f - half, cy = float(w.y - vy_) + 0.5f - half;
            lyt::SetPosition(c->all, ox + cx * Tile, oy - cy * Tile);
            SetRotateZ(c->rotate, 0.0f);
            Calc(*c, w.look);
            order_[order_count_++] = c;
        }
    }
}

// コマの見た目を焼く（アニメを結ぶ → フレーム → 計算 → 外す。値はペインに残る）。建物には当てない。
void MapBoard::Calc(Chip &c, std::uint8_t look) {
    auto *node = c.layout.Node();
    if (c.kind >= Building || (look == Plain && c.look == Plain)) { node->vptr->calculate(node); return; }
    Anim ids[4];
    float frames[4];
    unsigned n = 0;
    // 旧版との差: 持ち上げたコマを普通・選択のコマに回した時は、drag が動かした値を先頭へ戻す（旧版は drag の最後の見た目が残った）。
    if (c.look == Carried && look != Carried) { ids[n] = Drag; frames[n++] = 0.0f; }
    const float loop = float(frame_ % AnimLoopLength);
    switch (look) {
    case Plain: // 解除 = touch・select の先頭
        ids[n] = Touch; frames[n++] = 0.0f;
        ids[n] = Select; frames[n++] = 0.0f;
        break;
    case Selected: // 選択 = touch・select の終わり ＋ 縞の流れ
        if (c.look != Selected) {
            ids[n] = Touch; frames[n++] = AnimTapEnd;
            ids[n] = Select; frames[n++] = AnimTapEnd;
        }
        ids[n] = Loop; frames[n++] = loop;
        break;
    case Carried: // 持ち上げ = drag（持ち上げてからのフレーム、4 フレームで止める）＋ 縞
        ids[n] = Drag; frames[n++] = float(carry_frames_ < AnimPulseEnd ? carry_frames_ : AnimPulseEnd);
        ids[n] = Loop; frames[n++] = loop;
        break;
    default: // 置いた直後 = drop2 ＋ 縞（まだ選択のまま）
        ids[n] = Drop2; frames[n++] = float(drop_frames_ < AnimPulseEnd ? drop_frames_ : AnimPulseEnd);
        ids[n] = Loop; frames[n++] = loop;
        break;
    }
    for (unsigned i = 0; i < n; ++i) {
        CALL(Layout_BindAnim)(node, &anims_[ids[i]]);
        CALL(UiAnim_SetFrame)(&anims_[ids[i]], frames[i]);
    }
    node->vptr->calculate(node);
    for (unsigned i = 0; i < n; ++i) CALL(Layout_UnbindAnim)(node, &anims_[ids[i]]);
    c.look = look;
}

void MapBoard::Update() {
    if (!built_ || abandoned_) return;
    // 部屋が変わったら、アニメを待たずに描くのをやめる（壊すのは BottomScreenPanel が数フレーム後に）。
    if (RoomId() != room_id_) { abandoned_ = true; Detach(); return; }
    motion_.Step();
    board_.Node()->vptr->calculate(board_.Node()); // 盤面の中心の大域位置を今のフレームにする
    ++frame_;
    Assign();
    // 盤面を動かした・そのマスのアイテムが無くなった（基準のコマがほかへ回った）ら名前を隠す。
    if (name_chip_ && (vx_ != name_vx_ || vy_ != name_vy_ || ChipAt(name_x_, name_y_) != name_chip_)) HideName();
    // 範囲の枠: 引いている間は始点・終点の印と、中点・|差| + 10 の枠。離した後は枠だけ。
    frame_drawn_ = frame_shown_;
    if (frame_shown_) {
        const float ox = room_->global_mtx[0][3], oy = room_->global_mtx[1][3], half = float(View) * 0.5f;
        const float ax = ox + (float(frame_a_[0] - vx_) - half) * Tile, ay = oy - (float(frame_a_[1] - vy_) - half) * Tile;
        const float bx = ox + (float(frame_b_[0] - vx_) - half) * Tile, by = oy - (float(frame_b_[1] - vy_) - half) * Tile;
        const float dx = bx - ax, dy = by - ay;
        lyt::SetPosition(group_win_, ax + dx * 0.5f, ay + dy * 0.5f);
        lyt::SetSize(group_win_, (dx < 0 ? -dx : dx) + GroupPad, (dy < 0 ? -dy : dy) + GroupPad);
        lyt::SetPosition(group_start_, ax, ay);
        lyt::SetPosition(group_end_, bx, by);
        lyt::SetVisible(group_start_, frame_markers_);
        lyt::SetVisible(group_end_, frame_markers_);
    }
    StepList();
    NameCalc();
    const int decided = modes_.Frame(mode_, shown_ && mode_held_, mode_x_, mode_y_);
    if (decided >= 0) mode_decided_ = decided;
    if (label_text_ != label_shown_ && label_.Retext({{label_text_, 0, false}})) label_shown_ = label_text_;
    label_.Update();
}

bool MapBoard::Finished() const {
    // 一覧も閉じ終わってから（閉じ終わりで手のカーソルの状態をゲームが戻す）。
    return !built_ || abandoned_ || (motion_.Done() && !modes_.Animating() && label_.Finished() && !ListBusy());
}
bool MapBoard::Moving() const { return built_ && !motion_.Done(); }
bool MapBoard::Origin(float &x, float &y) const {
    if (!built_ || !room_) return false;
    x = room_->global_mtx[0][3]; y = room_->global_mtx[1][3];
    return true;
}

void MapBoard::Draw() {
    if (!built_ || abandoned_) return;
    board_.Commit(1);
    // 描く順: 盤面 → 建物とアイテムのコマ → モード一覧 → 範囲の枠 → 持ち上げたコマ → 左上の箱 → 名前の吹き出し → 範囲の一覧。
    const unsigned ghosts = ghost_start_ < order_count_ ? ghost_start_ : order_count_;
    for (unsigned k = 0; k < ghosts; ++k) order_[k]->layout.Commit(1);
    modes_.Draw();
    if (frame_drawn_) group_.Commit(1); else group_.Detach();
    for (unsigned k = ghosts; k < order_count_; ++k) order_[k]->layout.Commit(1);
    label_.Draw();
    if (name_built_) Link(NameLayout());
    auto *list = reinterpret_cast<SsysMaLayoutNode *>(List()->layout);
    if (ListBusy()) Link(list); else if (list_made_) Unlink(list);
}

void MapBoard::Detach() {
    board_.Detach();
    group_.Detach();
    modes_.Detach();
    label_.Detach();
    if (name_made_) Unlink(NameLayout());
    if (list_made_) Unlink(reinterpret_cast<SsysMaLayoutNode *>(List()->layout));
    if (chips_) for (unsigned i = 0; i < made_; ++i) chips_[i].layout.Detach();
}

void MapBoard::Reset() {
    Detach();
    if (chips_) for (unsigned i = 0; i < made_; ++i) chips_[i].layout.Reset();
    chips_.reset();
    made_ = order_count_ = want_count_ = 0;
    name_chip_ = nullptr;
    name_x_ = name_y_ = -1;
    if (name_made_) {
        if (name_built_) CALL(ssys_ma_lyt_Layout_UnbindAllAnimations)(NameLayout());
        CALL(ItemSelectNameWindow_Dtor)(reinterpret_cast<ItemSelectNameWindow *>(name_));
    }
    name_made_ = name_loaded_ = name_built_ = false;
    if (list_made_) {
        if (list_built_) CALL(ssys_ma_lyt_Layout_UnbindAllAnimations)(reinterpret_cast<SsysMaLayoutNode *>(List()->layout));
        CALL(ItemSelectWindow_Dtor)(List());
    }
    list_made_ = list_loaded_ = list_built_ = false;
    list_decided_ = -1; list_prev_ = 0;
    for (auto &h : list_hold_) h = 0;
    ghost_start_ = 0;
    group_.Reset();
    group_win_ = group_start_ = group_end_ = nullptr;
    frame_shown_ = frame_drawn_ = false;
    modes_.Destroy(); // 借りた矢印の材質を戻してから壊す
    mode_held_ = false; mode_decided_ = -1;
    label_.Reset();
    label_set_ = label_ready_ = false;
    label_shown_.clear();
    if (anims_made_) for (auto &a : anims_) CALL(UiAnim_Dtor)(&a);
    anims_made_ = false;
    motion_.Reset();
    board_.Reset();
    arc_.Reset();
    room_ = nullptr;
    room_id_ = -1;
    built_ = shown_ = abandoned_ = false;
    frame_ = 0;
}
#undef CALL
} // namespace gohan::game
