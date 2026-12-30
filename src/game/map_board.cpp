#include "game/map_board.hpp"
#include "map_layout.hpp"
#include <iterator>

namespace gohan::game::map {
static_assert(std::size(layout::Buttons) == ButtonCount && layout::Slots == int(Slots) && layout::BagColumns == int(Recent) && layout::Marks == int(terrain::MaxMarks));
static_assert(layout::MapW == Width && layout::MapH == Height && layout::Side == Side);
Hit HitTest(int x, int y, bool bag) {
    using namespace layout;
    const auto inside = [x, y](float left, float top, float width, float height) { return float(x) >= left && float(x) < left + width && float(y) >= top && float(y) < top + height; };
    for (unsigned i = 0; i < ButtonCount; ++i) {
        const auto part = Part(i);
        if (bag && part != Part::Smaller && part != Part::Larger && part != Part::Item) continue; // 持ち物の下に隠れている
        if (const auto &b = Buttons[i]; inside(b.x, b.y, b.w, b.h)) return {part};
    }
    if (!bag) return {inside(MapX, MapY, MapW, MapH) ? Part::Map : Part::None};
    for (int i = 0; i < layout::Slots; ++i)
        if (inside(float(BagX + i % BagColumns * BagDx) - float(BagDx) / 2, float(BagRows[i / BagColumns]) - 19.0f, float(BagDx), 38)) return {Part::Slot, i};
    return {};
}
} // namespace gohan::game::map

#ifdef __3DS__
#include "game/editor_look.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace gohan::game::map {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr unsigned MainCommands = 0x20000, GroupCommands = 4096, CommandSpare = 0x8000, ResourceSpare = 0x10000;
constexpr std::uint8_t Priority = 0xFF;
constexpr unsigned BackFrames = 125, RingFrames = 150; // 背景と、輪の 1 周。ゲームと同じ
constexpr float GroupPad = 10.0f;                      // 範囲の枠の大きさ = |差| + 10
constexpr float BagHeight = 190;
constexpr unsigned NameLayoutOffset = 624;             // 名前の窓の中の Layout
constexpr const char *NoMemory = "画面を出すメモリが足りません。部屋を移ってから、もう一度開いてください", *NoLayout = "画面を組み立てられませんでした";
// 範囲の一覧の行の決定音（ゲームの選択肢の種類ごとの音から: 複製・消す・決定・決定・やめる）。
const ChoiceWindow::Row ListRowData[Board::ListRows] = {
    {u"複製", 0x01000395}, {u"削除", 0x01000393}, {u"埋める", 0x0100038E}, {u"移動", 0x0100038E}, {u"やめる", 0x01000392}};
using NameShowFn = void (*)(void *window, void *word, NwLytPane *anchor, const float *offset);
using ItemWordFn = void *(*)(void *buffer, const std::uint32_t *item, void *design_owner);
int RoomId() { return CALL(Room_GetCurrentId)(); }
float Ease(float t) { t = 1 - t; return 1 - t * t * t; }
void Clip(NwLytPicture *p, float x, float y, float w, float h, float u, float v, float du, float dv) { editor::Clip(p, float(Width), float(Height), x, y, w, h, u, v, du, dv); }
} // namespace

NwLytPane *Board::Find(const char *format, int index) {
    char name[20];
    std::snprintf(name, sizeof(name), format, index);
    return main_.Find(name);
}
SsysMaLayoutNode *Board::NameLayout() { return reinterpret_cast<SsysMaLayoutNode *>(name_ + NameLayoutOffset); }

// ---- 組み立て（1 フレームに 1 段）----
PanelBuild Board::Build() {
    if (*failure_) return PanelBuild::Failed;
    if (!assets_ || assets_->archive.empty()) return Fail("画面の部品がありません");
    if (room_ < 0) room_ = RoomId();
    // 読み込みの途中では壊さない（BottomScreenPanel は Building の間 Reset しない）。どちらの窓も、自分の保持体に読む。
    auto *window = reinterpret_cast<ItemSelectNameWindow *>(name_);
    if (!name_made_) { CALL(ItemSelectNameWindow_Ctor)(window); name_made_ = true; }
    if (!name_loaded_) {
        if (!CALL(ItemSelectNameWindow_LoadArcStep)(window)) return PanelBuild::Pending;
        name_loaded_ = true;
    }
    if (!list_.LoadStep()) return PanelBuild::Pending;
    if (!arc_.Ready()) {
        const auto bytes = std::uint32_t(assets_->archive.size()) + (pixels_.Get() ? 0 : PixelBytes) + ResourceSpare;
        if (!heap::LayoutReserveLeft() || !heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, PixelBytes) ||
            !heap::Measure(heap::Kind::Command, 0x80).Allows(MainCommands + GroupCommands + CommandSpare, MainCommands)) return Fail(NoMemory);
        if (!pixels_.Get() && !pixels_.Allocate(heap::Kind::Resource, PixelBytes, 0x80)) return Fail(NoMemory);
        if (!arc_.Copy(assets_->archive.data(), assets_->archive.size(), true)) return Fail("画面の部品を読み込めませんでした");
        return PanelBuild::Pending;
    }
    if (!main_.Ready()) {
        if (!main_.BuildData(arc_, {std::begin(layout::Main), std::end(layout::Main)}, MainCommands, Priority)) return Fail(NoLayout);
        return PanelBuild::Pending;
    }
    if (!heap::LayoutReserveLeft()) return Fail(NoMemory);
    if (!name_built_) {
        CALL(ItemSelectNameWindow_Build)(window, nullptr);
        name_built_ = true;
        return PanelBuild::Pending;
    }
    if (!group_.Ready()) {
        if (!group_.BuildData(arc_, assets_->group, GroupCommands, 2)) return Fail(NoLayout);
        group_win_ = group_.Find("W_Group_00"); group_start_ = group_.Find("P_Start_00"); group_end_ = group_.Find("P_End_00");
        if (!group_win_ || !group_start_ || !group_end_) return Fail(NoLayout);
        return PanelBuild::Pending;
    }
    if (!list_.Built()) return list_.Build() ? PanelBuild::Pending : Fail("一覧を組み立てられませんでした");
    for (const char *name : {"Back", "N_Map", "N_Tool", "N_Bag", "N_Foot", "Map", "Now", "RingB", "RingF", "ItT", "zmT", "szT"})
        if (!main_.Find(name)) return Fail(NoLayout);
    for (unsigned i = 0; i < ButtonCount; ++i) {
        const auto *pane = main_.Find(layout::Buttons[i].name);
        if (!pane && Part(i) != Part::Item) return Fail(NoLayout); // アイテムの絵は、組になっていない
        rest_[i] = pane ? pane->translate[1] : 0;
    }
    for (int i = 0; i < layout::Marks; ++i) mark_panes_[i] = Picture("h%02d", i);
    canvas_.assign(std::size_t(Width * Height), 0);
    icons_.Open({assets_->hidden.data.get(), assets_->hidden.size});
    placed_.fill(0xFFFFFFFF);
    built_ = redraw_ = true;
    applied_valid_ = false;
    return PanelBuild::Ready;
}
void Board::Show(bool shown) {
    if (!built_ || shown_ == shown) return;
    frame_ = frame_ && frame_ < Slide ? Slide - frame_ : 0; // 途中で反転したら、進んだ分だけ戻る
    shown_ = shown;
    if (!shown) { HideName(); CloseList(); list_keys_ = {}; } // 退場の間に一覧を閉じ終える
}
bool Board::Finished() const {
    return !built_ || abandoned_ || (!shown_ && frame_ >= Slide && !ListBusy()); // 一覧も閉じ終わってから（終わりに、手のカーソルの状態をゲームが戻す）
}

// ---- 地図 ----
void Board::SetCells(std::span<const Want> cells) {
    if (cells.size() == cells_.size() && std::equal(cells.begin(), cells.end(), cells_.begin())) return;
    cells_.assign(cells.begin(), cells.end());
    redraw_ = true;
}
void Board::DrawMap() {
    const auto &v = view_, &was = applied_;
    const bool moved = !applied_valid_ || redraw_ || v.tile != was.tile || v.left != was.left || v.top != was.top || v.show_marks != was.show_marks;
    if (!moved && icons_seen_ == icons_.Revision()) return;
    if (cells_.size() != std::size_t(Width / v.tile * (Height / v.tile))) return; // マスがまだ届いていない
    redraw_ = false;
    icons_seen_ = icons_.Revision();
    icons_.Sweep(moved);
    std::vector<Cell> cells(cells_.size());
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const auto &from = cells_[i];
        auto &to = cells[i];
        to.any = (from.value & 0x7FFF) != NoItem;
        to.house = from.house && v.show_marks;
        to.kind = from.kind;
        to.chosen = from.chosen;
        if (to.any && v.tile >= IconTile) to.icon = icons_.Find(from.value);
    }
    Render({&assets_->town, &assets_->chips, v.tile, v.left, v.top, cells}, canvas_);
    auto *pixels = Pixels(unsigned(buffer_) * PictureBytes);
    Tile(canvas_, pixels);
    CALL(GpuCache_QueueFlushRange)(pixels, PictureBytes);
    lyt::SetTexture(Picture("Map"), pixels, unsigned(Side), unsigned(grass::Format::Rgb565));
    buffer_ ^= 1;
}
void Board::ApplyMarks() {
    const auto &v = view_, &was = applied_;
    const bool other = !applied_valid_ || v.mark_count != was.mark_count || v.marks != was.marks;
    if (!other && v.show_marks == was.show_marks && v.tile == was.tile && v.left == was.left && v.top == was.top) return;
    const bool near = v.tile >= IconTile; // 近い時は、マスの下の端に立つように下げる
    const int size = v.tile >= 24 ? 32 : 16;
    for (int i = 0; i < layout::Marks; ++i) {
        auto *picture = mark_panes_[i];
        const auto &mark = v.marks[std::size_t(i)];
        const auto look = terrain::LookOf(mark.kind);
        const bool any = unsigned(i) < v.mark_count;
        if (any && other) {
            lyt::SetTexture(picture, arc_, look.second ? "tc_mpi_B_00.bclim" : "tc_mpi_A_00.bclim");
            picture->pane.rotate[2] = float(look.turn);
        }
        if (!any || !v.show_marks) { lyt::SetVisible(&picture->pane, false); continue; }
        const int x = (int(mark.x) - v.left) * v.tile + v.tile / 2 + look.right, y = (int(mark.y) - v.top) * v.tile + v.tile / 2 - look.up + (near ? v.tile / 2 : 0);
        Clip(picture, float(x - size / 2), float(y - size / 2), float(size), float(size), float(look.column) / 4, float(look.row) / 4, .25f, .25f);
    }
}
// 広さの枠: 外側に濃い 1 画素、内側に白い 2 画素（村全体の時は 1 画素）。
void Board::ApplyRange() {
    const auto &v = view_;
    const float size = float(v.side * v.tile), x = float((v.at_x - v.side / 2 - v.left) * v.tile), y = float((v.at_y - v.side / 2 - v.top) * v.tile);
    const float thick = v.tile >= 4 ? 2 : 1;
    const auto box = [&](int first, float left, float top, float side, float line) {
        const float rects[4][4] = {{left, top, side, line}, {left, top + side - line, side, line}, {left, top + line, line, side - 2 * line}, {left + side - line, top + line, line, side - 2 * line}};
        for (int i = 0; i < 4; ++i) {
            auto *p = Picture("e%d", first + i);
            if (v.range) Clip(p, rects[i][0], rects[i][1], rects[i][2], rects[i][3], 0, 0, 1, 1);
            else lyt::SetVisible(&p->pane, false);
        }
    };
    box(0, x - 1, y - 1, size + 3, 1);
    box(4, x, y, size + 1, thick);
}
// 範囲の枠: 引いている間は始点・終点の印と、中点・|差| + 10 の枠。離した後は枠だけ。見えない所は切る。
void Board::ApplyFrame() {
    const int columns = Width / view_.tile, rows = Height / view_.tile;
    const auto place = [&](const int (&line)[2], float &x, float &y) {
        const int i = std::clamp(line[0] - view_.left, 0, columns), j = std::clamp(line[1] - view_.top, 0, rows);
        x = float(layout::MapX + i * view_.tile) - 160.0f; y = 120.0f - float(layout::MapY + j * view_.tile);
    };
    const auto away = [](int a, int b, int from, int count) { return std::max(a, b) <= from || std::min(a, b) >= from + count; }; // 全部が見える所の外
    frame_drawn_ = frame_shown_ && !view_.bag && (frame_markers_ || (!away(frame_a_[0], frame_b_[0], view_.left, columns) && !away(frame_a_[1], frame_b_[1], view_.top, rows)));
    if (!frame_drawn_) return;
    float ax, ay, bx, by;
    place(frame_a_, ax, ay); place(frame_b_, bx, by);
    lyt::SetPosition(group_win_, (ax + bx) / 2, (ay + by) / 2);
    lyt::SetSize(group_win_, std::fabs(bx - ax) + GroupPad, std::fabs(by - ay) + GroupPad);
    lyt::SetPosition(group_start_, ax, ay);
    lyt::SetPosition(group_end_, bx, by);
    lyt::SetVisible(group_start_, frame_markers_);
    lyt::SetVisible(group_end_, frame_markers_);
}

// ---- ボタンと、下の欄 ----
void Board::Press(Part part, bool on, bool off) {
    const char *name = layout::Buttons[unsigned(part)].name;
    auto *group = main_.Find(name);
    const bool key = part == Part::Smaller || part == Part::Larger;
    lyt::SetPosition(group, group->translate[0], rest_[unsigned(part)] - (on ? key ? 1.0f : 2.0f : 0.0f));
    if (key) editor::Key(main_, arc_, name, on);
    else if (part == Part::Close) editor::Common(main_, name, on ? 1 : 0, on);
    else {
        editor::Dark(main_, name, off ? editor::Slab::Off : on ? editor::Slab::Held : editor::Slab::Plain);
        if (part != Part::ZoomIn && part != Part::ZoomOut) return;
        const editor::Colour dim[] = {{205, 196, 186, 0}, {205, 196, 186, 255}}, clear[] = {{255, 255, 200, 0}, {255, 255, 255, 255}};
        char icon[8];
        std::snprintf(icon, sizeof(icon), "%si", name);
        for (unsigned i = 0; i < 2; ++i) editor::Paint(Picture(icon), i, off ? dim[i] : clear[i]);
    }
}
void Board::ApplyTools() {
    const auto &now = view_, &was = applied_;
    const bool all = !applied_valid_;
    const auto off = [](const View &v, Part part) { return (part == Part::ZoomIn && !v.larger) || (part == Part::ZoomOut && !v.smaller); };
    const auto held = [&](const View &v, Part part) { return (v.pressed.part == part && !off(v, part)) || unsigned(part) == v.mode || (part == Part::Marks && v.show_marks); };
    for (unsigned i = 0; i < ButtonCount; ++i) {
        const auto part = Part(i);
        if (part == Part::Item) continue;
        if (all || held(now, part) != held(was, part) || off(now, part) != off(was, part)) Press(part, held(now, part), off(now, part));
    }
    char text[16];
    if (all || now.tile != was.tile) { std::snprintf(text, sizeof(text), "×%d", now.tile / 2); editor::Text(main_, "zmT", text); }
    if (all || now.size != was.size) { std::snprintf(text, sizeof(text), "%d", now.size); editor::Text(main_, "szT", text); }
}
// 絵が読めたら貼る。貼ってある物と同じなら何もしない。
bool Board::PutIcon(unsigned place, const char *pane, int index, std::uint32_t item) {
    if (placed_[place] == item) return true;
    auto *picture = Picture(pane, index);
    const bool none = (item & 0x7FFF) == NoItem;
    const auto *raw = none ? nullptr : icons_.FindRaw(item);
    lyt::SetVisible(&picture->pane, raw != nullptr);
    if (!raw) { placed_[place] = none ? item : 0xFFFFFFFF; return none; }
    auto *pixels = Pixels(2 * PictureBytes + place * IconBytes);
    std::memcpy(pixels, raw->data(), IconBytes);
    CALL(GpuCache_QueueFlushRange)(pixels, unsigned(IconBytes));
    lyt::SetTexture(picture, pixels, unsigned(IconSide), unsigned(grass::Format::Etc1A4));
    placed_[place] = item;
    return true;
}
void Board::ApplyItem() {
    if (named_seen_ != icons_.Named()) { named_seen_ = icons_.Named(); placed_.fill(0xFFFFFFFF); } // 表を読む前に貼った葉の絵を、貼り直す
    PutIcon(Slots, "Now", 0, view_.item);
    if (view_.bag) for (unsigned i = 0; i < Slots; ++i) PutIcon(i, "c%02d", int(i), view_.slots[i]);
    if (!applied_valid_ || view_.name != applied_.name) {
        constexpr float Size = 18, Room = 154;
        auto *box = reinterpret_cast<NwLytTextBox *>(main_.Find("ItT"));
        editor::Text(main_, "ItT", view_.name.c_str());
        box->font_width = Size * .75f; box->font_height = Size;
        const float width = lyt::TextWidth(box, box->string, box->string_length); // 長い名前は、欄に入るまで小さくする
        if (width > Room) { box->font_width *= Room / width; box->font_height *= Room / width; }
        box->dirty |= 1u;
    }
    const bool ring = view_.bag && view_.chosen >= 0;
    lyt::SetVisible(Find("RingB"), ring);
    lyt::SetVisible(Find("RingF"), view_.bag);
    if (ring) {
        using namespace layout;
        lyt::SetPosition(Find("RingB"), float(BagX + view_.chosen % BagColumns * BagDx) - 160.0f, -float(BagRows[view_.chosen / BagColumns]));
    }
    if (view_.bag) { // 輪は、絵の座標を回す。150 コマで 1 周
        const float turn = -6.2831853f * float(time_ % RingFrames) / RingFrames, c = std::cos(turn), s = std::sin(turn);
        float uv[4][2];
        for (int i = 0; i < 4; ++i) {
            const float x = i % 2 ? .5f : -.5f, y = i / 2 ? .5f : -.5f;
            uv[i][0] = x * c - y * s + .5f; uv[i][1] = x * s + y * c + .5f;
        }
        for (const char *name : {"RingB", "RingF"}) lyt::SetUv(Picture(name), 0, uv);
    }
}

// ---- 名前の吹き出し ----
void Board::Name(int x, int y, std::uint32_t value, float at_x, float at_y, float height) {
    if (!name_built_ || (value & 0x7FFF) == NoItem) { HideName(); return; }
    name_anchor_.global_mtx[0][3] = at_x - 160.0f;
    name_anchor_.global_mtx[1][3] = 120.0f - at_y;
    name_anchor_.height = height;
    const float none[3]{};
    void *word = reinterpret_cast<ItemWordFn>(ItemName_MakeWordFix_addr)(word_, &value, nullptr);
    reinterpret_cast<NameShowFn>(ItemSelectNameWindow_Show_addr)(name_, word, &name_anchor_, none);
    name_on_ = name_fresh_ = true; name_x_ = x; name_y_ = y;
}
void Board::ShowName(int x, int y, std::uint32_t value) {
    const float tile = float(view_.tile);
    Name(x, y, value, float(layout::MapX) + (float(x - view_.left) + .5f) * tile, float(layout::MapY) + (float(y - view_.top) + .5f) * tile, std::max(tile, 12.0f));
}
void Board::ShowNameAtPoint(int x, int y, std::uint32_t value, int px, int py) { Name(x, y, value, float(px), float(py), 40.0f); }
void Board::HideName() {
    if (name_built_ && name_on_) CALL(ItemSelectNameWindow_Hide)(reinterpret_cast<ItemSelectNameWindow *>(name_));
    name_on_ = false;
    name_x_ = name_y_ = -1;
}
// 窓の状態の calc（メンバ関数ポインタ: +12 = 関数か仮想表の位置、+16 = this の調整 × 2 ＋ 仮想の印）。
void Board::StepName() {
    if (!name_built_) return;
    auto *window = reinterpret_cast<ItemSelectNameWindow *>(name_);
    std::uintptr_t fn = window->calc_fn;
    const auto adjust = std::uint32_t(window->calc_adj);
    if (!fn && !(adjust & 1u)) return;
    auto *object = name_ + (std::int32_t(adjust) >> 1);
    if (adjust & 1u) fn = *reinterpret_cast<const std::uintptr_t *>(*reinterpret_cast<const std::uintptr_t *>(object) + fn);
    reinterpret_cast<void (*)(void *)>(fn)(object);
}
bool Board::OpenList(int x, int y) {
    if (!list_.Built() || ListBusy()) return false;
    HideName();
    // 基準 = マスの中心、大きさ = 1 マス。見えない所のマスなら、地図の端。
    const float tile = float(view_.tile);
    const float px = std::clamp((float(x - view_.left) + .5f) * tile, 0.0f, float(Width)), py = std::clamp((float(y - view_.top) + .5f) * tile, 0.0f, float(Height));
    return list_.Open(ListRowData, RowCancel, float(layout::MapX) + px - 160.0f, 120.0f - float(layout::MapY) - py, std::max(tile, 12.0f), {});
}

// ---- 毎フレーム ----
void Board::Animate() {
    ++time_;
    if (frame_ < Slide) ++frame_;
    if (view_.bag ? bag_frame_ < BagSlide : bag_frame_ > 0) bag_frame_ += view_.bag ? 1u : ~0u;
    // 出入り: 地図は左、道具は右、欄は下から滑り込む。
    const float t = float(frame_) / Slide, away = shown_ ? 1 - Ease(t) : t * t;
    const auto slide = [&](const char *name, float x, float y, float dx, float dy) { lyt::SetPosition(Find(name), x - 160.0f + dx * away, 120.0f - y + dy * away); };
    slide("N_Map", float(layout::MapX) + float(Width) / 2, float(layout::MapY) + float(Height) / 2, -240, 0);
    slide("N_Tool", 275, 91, 95, 0);
    slide("N_Foot", 160, 210.5f, 0, -62);
    Find("Back")->alpha = std::uint8_t(255 * (1 - away));
    // 持ち物は上から下りる。下り切ったら、後ろの地図と道具は描かない。
    const float open = Ease(float(bag_frame_) / BagSlide);
    lyt::SetVisible(Find("N_Bag"), bag_frame_ > 0);
    lyt::SetPosition(Find("N_Bag"), 0, 120 + BagHeight * (1 - open) + BagHeight * away);
    for (const char *name : {"N_Map", "N_Tool"}) lyt::SetVisible(Find(name), bag_frame_ < BagSlide);
    // 背景の模様が斜めに流れる。
    const float b = float(time_ % BackFrames) / BackFrames;
    const float back[4][2] = {{-b, -b}, {6.75f - b, -b}, {-b, 3.75f - b}, {6.75f - b, 3.75f - b}};
    lyt::SetUv(Picture("Back"), 0, back);
}
void Board::Update() {
    if (!built_ || abandoned_) return;
    // 部屋が変わったら、動きを待たずに描くのをやめる（壊すのは BottomScreenPanel が数フレーム後に）。
    if (RoomId() != room_) { abandoned_ = true; Detach(); return; }
    if (name_on_ && !name_fresh_ && applied_valid_ && (view_.tile != applied_.tile || view_.left != applied_.left || view_.top != applied_.top)) HideName();
    name_fresh_ = false;
    icons_.Step();
    DrawMap();
    ApplyMarks();
    ApplyRange();
    ApplyFrame();
    ApplyTools();
    ApplyItem();
    applied_ = view_;
    applied_valid_ = true;
    list_.Step(list_keys_);
    StepName();
    Animate();
}
void Board::Draw() {
    if (!built_ || abandoned_) return;
    // 描く順: 画面 → 範囲の枠 → 名前の吹き出し → 範囲の一覧。
    main_.Commit(1);
    if (frame_drawn_ && shown_) group_.Commit(1); else group_.Detach();
    if (name_built_) LinkLowerLayout(NameLayout());
    if (ListBusy()) LinkLowerLayout(list_.Layout()); else UnlinkLayout(list_.Layout());
}
void Board::Detach() {
    main_.Detach();
    group_.Detach();
    if (name_made_) UnlinkLayout(NameLayout());
    UnlinkLayout(list_.Layout());
}
void Board::Reset() {
    Detach();
    if (name_made_) {
        if (name_built_) CALL(ssys_ma_lyt_Layout_UnbindAllAnimations)(NameLayout());
        CALL(ItemSelectNameWindow_Dtor)(reinterpret_cast<ItemSelectNameWindow *>(name_));
    }
    name_made_ = name_loaded_ = name_built_ = name_on_ = false;
    name_x_ = name_y_ = -1;
    list_.Reset();
    group_.Reset();
    group_win_ = group_start_ = group_end_ = nullptr;
    main_.Reset();
    arc_.Reset();
    pixels_.Reset();
    icons_.Close();
    if (retired_) assets_.reset();
    std::vector<Want>().swap(cells_);
    std::vector<std::uint16_t>().swap(canvas_);
    view_ = applied_ = {};
    frame_shown_ = frame_drawn_ = false;
    built_ = shown_ = abandoned_ = applied_valid_ = false;
    frame_ = bag_frame_ = 0;
    buffer_ = 0;
    named_seen_ = false;
    room_ = -1;
}
#undef CALL
} // namespace gohan::game::map
#endif
