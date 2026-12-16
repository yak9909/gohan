#include "game/room_catalog_window.hpp"
#include "core/utf.hpp"
#include "game/item_names.hpp"
#include "game/room_place.hpp"
#include <algorithm>
#include <cstdio>

namespace gohan::game::room_catalog {
namespace {
using namespace generated;
namespace items = room_items;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr std::uint8_t Priority = 0x88; // 模様替えの画面の共通のボタン（0x87）の手前
constexpr unsigned FrameCommands = 0x8000, GridCommands = 0x18000, NameCommands = 0x2000;
constexpr unsigned RetireFrames = 3; // 隠した絵の枠を使い回すまで（描き終わるのを待つ）
constexpr std::uint32_t IconBytes = RoomIcons::Slots * std::uint32_t(RoomIcons::Bytes);
// 描画の命令のヒープに残す空き。絵の枠はここに余裕があれば借りる。
constexpr std::uint32_t CommandFree = 0x40000, CommandContiguous = 0x20000;
constexpr std::uint32_t MotionSpare = 0x1000; // 動き 1 つを読むのに見込む大きさ
constexpr float PageWidth = 288.0f;
constexpr float IconOverhang = 6.3f; // 絵と決めた時の動きが、マスからはみ出す幅
constexpr unsigned IconSize = 64;
constexpr Rect GridArea{-1, 66, 321, 234};

// 窓ごとの違い。品の並びは資源の表から、部品の名前は決まった形から作る。
struct Shape {
    items::Window kind;
    const char *arc, *prefix;
    const char *second_group; // 出入りの動きを一緒に掛けるグループ
    unsigned tabs, kinds;
    Rect tab[Window::MaxTabs], back;
    bool counter; // 今のページ/全部のページの数字を出す
};
constexpr Shape Shapes[] = {
    {items::Window::Furniture, "hhd_catalog.arc", "hhd_catalog_ftr", nullptr, 4, 10,
     {{0, 1, 64, 29}, {64, 1, 128, 29}, {128, 1, 192, 29}, {192, 1, 256, 29}}, {256, 2, 320, 30}, false},
    {items::Window::Wall, "hhd_catalog_hang.arc", "hhd_catalog_hang", nullptr, 1, 6, {{0, 1, 120, 29}}, {256, 2, 320, 30}, false},
    {items::Window::Surface, "hhd_catalog_wall.arc", "hhd_catalog_wall", "G_Page_00", 2, 0,
     {{0, 1, 41, 29}, {42, 1, 84, 29}}, {257, 2, 320, 30}, true},
};
const Shape &ShapeOf(items::Window kind) {
    for (const auto &shape : Shapes) if (shape.kind == kind) return shape;
    return Shapes[0];
}
constexpr Rect KindRect(unsigned i) { return {6.0f + 34.0f * float(i), 29, std::min(38.0f + 34.0f * float(i), 320.0f), 61}; }
// 枠が初めの位置（左・中・右）にある時の、マスの範囲。
constexpr Rect CellRect(unsigned frame, unsigned cell) {
    const float x = -267.0f + PageWidth * float(frame) + 56.0f * float(cell / 3), y = 66.0f + 56.0f * float(cell % 3);
    return {x, y, x + 54, y + 54};
}
bool LoadMotion(lyt::GroupAnim &anim, lyt::Arc &arc, const char *prefix, const char *name) {
    char file[64];
    std::snprintf(file, sizeof(file), "%s_%s.bclan", prefix, name);
    return anim.Load(arc, file);
}
void Flush(const void *address, unsigned bytes) { CALL(GpuCache_QueueFlushRange)(address, bytes); }
void SetNumber(NwLytPane *pane, unsigned value) {
    if (!pane) return;
    char text[12];
    std::uint16_t wide[12];
    const int n = std::snprintf(text, sizeof(text), "%u", value);
    for (int i = 0; i < n; ++i) wide[i] = std::uint16_t(text[i]);
    CALL(nwlyt_TextBox_SetString)(reinterpret_cast<NwLytTextBox *>(pane), wide, 0, unsigned(n));
}
} // namespace

// ---- ボタン ----
void Button::Setup(lyt::Arc &arc, lyt::ArcLayout &layout, const char *prefix, const char *node, bool loops, bool release) {
    arc_ = &arc;
    layout_ = &layout;
    prefix_ = prefix;
    std::snprintf(node_, sizeof(node_), "%s", node);
    loops_ = loops;
    release_ = release;
}
bool Button::Play(Motion motion, bool last) {
    if (!arc_ || (motion == Loop && !loops_)) return false;
    auto &anim = motion_[motion];
    if (!anim.Loaded()) {
        // 動きは後から少しずつ読むので、その度にゲームの使う空きを守る。
        if (!heap::Measure(heap::Kind::Resource).Allows(room_place::HeapReserve + MotionSpare, 0)) return false;
        constexpr const char *Names[] = {"touch", "touch_ok", "select", "select_ok", "loop"};
        char file[64];
        std::snprintf(file, sizeof(file), "%s_%s_%s.bclan", prefix_, node_, Names[motion]);
        if (!anim.Load(*arc_, file) || !room_place::HeapRoom()) { anim.Reset(); return false; }
    }
    char group[16];
    std::snprintf(group, sizeof(group), "%s_G_%s", node_, motion == Loop ? "Loop" : "Btn");
    return anim.Bind(*layout_, group, last ? anim.Last() : 0);
}
void Button::Stop(Motion motion) {
    if (release_) motion_[motion].Reset();
    else motion_[motion].Unbind();
}
void Button::StopAll() {
    for (int i = 0; i < Motions; ++i) Stop(Motion(i));
    returning_ = false;
}
void Button::Reset() {
    for (auto &anim : motion_) anim.Reset();
    returning_ = false;
}
void Button::Press() {
    StopAll();
    Play(Select, true);
    Play(Touch, false);
}
void Button::Decide() {
    Stop(Touch);
    Stop(Select);
    Play(TouchOk, false);
    Play(SelectOk, false);
}
void Button::Selected(bool tab) {
    StopAll();
    Play(tab ? SelectOk : Select, true);
    if (tab) Play(Loop, false);
}
// 動きを外しても、ペインは最後に書かれた値のまま残る。戻すには初めのコマを書く。
void Button::Rest() {
    const bool touched = std::any_of(motion_, motion_ + Motions, [](const auto &anim) { return anim.Loaded(); });
    StopAll();
    if (!touched) return;
    for (const auto motion : {Select, Touch}) {
        if (!Play(motion, false)) continue;
        motion_[motion].Hold();
        if (!release_) continue;
        motion_[motion].Apply();
        Stop(motion);
    }
}
void Button::Unselect(bool keep_selected, bool loop_after) {
    Stop(TouchOk);
    Stop(SelectOk);
    Stop(Loop);
    if (motion_[Touch].Loaded()) motion_[Touch].Reverse();
    if (!keep_selected && motion_[Select].Loaded()) motion_[Select].Reverse();
    returning_ = true;
    keep_selected_ = keep_selected;
    loop_after_ = loop_after;
}
void Button::Step() {
    for (auto &anim : motion_) anim.Step();
    if (!returning_ || !motion_[Touch].Done() || !(keep_selected_ || motion_[Select].Done())) return;
    returning_ = false;
    if (release_) {
        motion_[Touch].Apply();
        Stop(Touch);
        if (!keep_selected_) {
            motion_[Select].Apply();
            Stop(Select);
        }
    }
    if (loop_after_) Play(Loop, false);
}

// ---- 窓 ----
const char *Window::ArcName(items::Window kind) { return ShapeOf(kind).arc; }
Window::~Window() { icons_.SetMemory(nullptr); } // 絵の枠は、この後で部品を全部返してから返る

bool Window::HeapLeft() const { return room_place::HeapRoom(); }
Fault Window::Build(const core::files::Buffer &file, const Spot &spot, unsigned now) {
    const auto &shape = ShapeOf(kind_);
    const auto bytes = std::uint32_t(file.size);
    if (!file) return Fault::Layout;
    if (!heap::LayoutRoom()) return Fault::Memory;
    // 絵の枠（96 KiB）は、描画の命令のヒープに余裕があればそちらへ。無ければ読み込みのヒープへ。
    constexpr std::uint32_t Commands = FrameCommands + GridCommands + NameCommands + 0x1000, Header = 0x80 + 20;
    bool in_commands = heap::Measure(heap::Kind::Command, 0x80)
                           .Allows(CommandFree + Commands + IconBytes + Header, CommandContiguous + Commands + IconBytes + Header) &&
                       icon_memory_.Allocate(heap::Kind::Command, IconBytes, 0x80);
    const auto room = heap::Measure(heap::Kind::Resource, 0x80);
    if (!room.Allows(room_place::HeapReserve + bytes + (in_commands ? 0 : IconBytes), room_place::HeapReserve)) return Fault::Memory;
    if (!in_commands && !icon_memory_.Allocate(heap::Kind::Resource, IconBytes, 0x80)) return Fault::Memory;
    for (auto &slot : slots_) slot.retired = now - RetireFrames;

    if (!arc_.Copy(file.data.get(), file.size, true)) return Fault::Layout;
    char name[64];
    std::snprintf(name, sizeof(name), "%s.bclyt", shape.prefix);
    if (!frame_.Build(arc_, name, FrameCommands, Priority) || !grid_.Build(arc_, "hhd_catalog_grid.bclyt", GridCommands, Priority) ||
        !name_.Build(arc_, "hhd_catalog_name.bclyt", NameCommands, Priority))
        return Fault::Layout;
    if (!LoadMotion(in_, arc_, shape.prefix, "in") || !LoadMotion(out_, arc_, shape.prefix, "out") ||
        !LoadMotion(loop_, arc_, shape.prefix, "loop") || (shape.kinds && !LoadMotion(kinds_, arc_, shape.prefix, "kind")) ||
        !LoadMotion(grid_in_, arc_, "hhd_catalog_grid", "in") || !LoadMotion(grid_out_, arc_, "hhd_catalog_grid", "out") ||
        !LoadMotion(grid_kinds_, arc_, "hhd_catalog_grid", "kind") || !LoadMotion(name_in_, arc_, "hhd_catalog_name", "in_name") ||
        !LoadMotion(name_out_, arc_, "hhd_catalog_name", "out_name"))
        return Fault::Layout;

    char node[8];
    tab_count_ = shape.tabs;
    for (unsigned i = 0; i < tab_count_; ++i) {
        if (!table_.Find(kind_, i)) return Fault::Layout;
        std::snprintf(node, sizeof(node), "t%02u", i);
        tabs_[i].Setup(arc_, frame_, shape.prefix, node, true, true);
    }
    kind_count_ = shape.kinds;
    for (unsigned i = 0; i < kind_count_; ++i) {
        std::snprintf(node, sizeof(node), "k%02u", i);
        kind_buttons_[i].Setup(arc_, frame_, shape.prefix, node, false, true);
    }
    back_.Setup(arc_, frame_, shape.prefix, "bk00", false, true);
    for (unsigned f = 0; f < PageSlider::Frames; ++f) {
        std::snprintf(name, sizeof(name), "p%u", f);
        page_pane_[f] = grid_.Find(name);
        if (!page_pane_[f]) return Fault::Layout;
        page_x_[f] = page_pane_[f]->translate[0];
        page_y_[f] = page_pane_[f]->translate[1];
        for (unsigned c = 0; c < Cells; ++c) {
            std::snprintf(node, sizeof(node), "p%uc%02u", f, c);
            cells_[f][c].Setup(arc_, grid_, "hhd_catalog_grid", node, false, true);
            cell_pane_[f][c] = grid_.Find(node);
            std::snprintf(name, sizeof(name), "%s_P_Tum", node);
            cell_icon_[f][c] = reinterpret_cast<NwLytPicture *>(grid_.Find(name));
            if (!cell_pane_[f][c] || !cell_icon_[f][c]) return Fault::Layout;
            lyt::SetVisible(&cell_icon_[f][c]->pane, false);
        }
    }
    in_.Bind(frame_, "G_InOut", 0, shape.second_group);
    loop_.Bind(frame_, "G_Loop");
    if (kind_count_) kinds_.Bind(frame_, "G_Kind");
    grid_in_.Bind(grid_, "G_InOut");
    grid_kinds_.Bind(grid_, "G_Kind");
    name_out_.Bind(name_, "G_Name_00", name_out_.Last()); // 吹き出しは閉じた形で始める
    SelectTab(spot.valid && spot.tab < tab_count_ ? spot.tab : 0);
    if (spot.valid) {
        slider_.Restore(spot.position);
        FollowPage();
    }
    // 組めても、ゲームの使う空きを食い切る窓は出さない。
    if (!HeapLeft() || !heap::LayoutRoom() || (in_commands && !heap::Measure(heap::Kind::Command, 0x80).Allows(CommandFree, CommandContiguous)))
        return Fault::Memory;
    icons_.SetMemory(icon_memory_.Get());
    return Fault::None;
}

float Window::Shift(unsigned frame) const { return slider_.X(int(frame)) - page_x_[frame]; }
Hit Window::Test(float x, float y, unsigned &index) const {
    const auto &shape = ShapeOf(kind_);
    for (index = 0; index < tab_count_; ++index) if (shape.tab[index].Has(x, y)) return Hit::Tab;
    index = 0;
    if (shape.back.Has(x, y)) return Hit::Back;
    const unsigned kinds = std::min<unsigned>(kind_count_, Tab()->kind_count);
    for (index = 0; index < kinds; ++index) if (KindRect(index).Has(x, y)) return Hit::Kind;
    index = 0;
    if (!GridArea.Has(x, y)) return Hit::None;
    for (unsigned f = 0; f < PageSlider::Frames; ++f)
        for (unsigned c = 0; c < Cells; ++c)
            if (CellRect(f, c).Has(x, y, Shift(f)) && ItemAt(f * Cells + c)) {
                index = f * Cells + c;
                return Hit::Cell;
            }
    return Hit::Grid;
}
Button *Window::At(Hit hit, unsigned index) {
    switch (hit) {
    case Hit::Tab: return &tabs_[index];
    case Hit::Kind: return &kind_buttons_[index];
    case Hit::Back: return &back_;
    case Hit::Cell: return &cells_[index / Cells][index % Cells];
    default: return nullptr;
    }
}
const items::Item *Window::ItemAt(unsigned cell) const { return table_.At(*Tab(), slider_.Page(int(cell / Cells)), cell % Cells); }

void Window::SelectTab(unsigned tab) {
    if (tab_ < tab_count_) tabs_[tab_].Rest();
    tab_ = tab;
    tabs_[tab].Selected(true);
    const auto kinds = table_.Kinds(*Tab());
    for (unsigned i = 0; i < kind_count_; ++i) {
        auto &button = kind_buttons_[i];
        button.Rest();
        const bool used = i < kinds.size();
        lyt::SetVisible(frame_.Find(button.Node()), used);
        if (!used) continue;
        char icon[16];
        std::snprintf(icon, sizeof(icon), "%s_P_Btn", button.Node());
        lyt::SetTexture(reinterpret_cast<NwLytPicture *>(frame_.Find(icon)), arc_, kinds[i].icon);
    }
    kind_index_ = -1;
    slider_.Reset(PageWidth, int(table_.Pages(*Tab())), 0);
    for (auto &page : cells_) for (auto &cell : page) cell.Rest();
    HideName();
    FollowPage();
}
void Window::SelectKind(unsigned kind) {
    slider_.Reset(PageWidth, int(table_.Pages(*Tab())), -PageWidth * float(table_.FirstPage(*Tab(), int(kind))));
    HideName();
    FollowPage();
    kind_buttons_[kind].PlayTouchOk();
}
bool Window::FollowPage() {
    if (ShapeOf(kind_).counter) {
        SetNumber(frame_.Find("T_Page_01"), unsigned(std::max(slider_.Current(), 0)) + 1);
        SetNumber(frame_.Find("T_Page_00"), table_.Pages(*Tab()));
    }
    const int kind = table_.Locate(*Tab(), slider_.Current()).kind;
    if (kind < 0 || kind == kind_index_) return false;
    if (kind_index_ >= 0 && unsigned(kind_index_) < kind_count_) kind_buttons_[kind_index_].Unselect(false, false);
    kind_index_ = kind;
    if (unsigned(kind) < kind_count_) kind_buttons_[kind].Selected(false);
    return true;
}
void Window::HideName() {
    if (!name_shown_) return;
    name_shown_ = false;
    name_out_.Bind(name_, "G_Name_00");
}
void Window::ShowName(unsigned cell) {
    const auto *item = ItemAt(cell);
    if (!item) return;
    char utf8[192];
    char16_t wide[64];
    items::Item copy = *item;
    game::items::SharedNames().NameUtf8(copy.id, utf8, sizeof(utf8));
    const unsigned length = unsigned(core::ToUtf16(utf8, wide, std::size(wide)).written);
    const auto *text = reinterpret_cast<const std::uint16_t *>(wide);
    auto *box = reinterpret_cast<NwLytTextBox *>(name_.Find("T_Name_00"));
    auto *window = name_.Find("W_Name_00"), *shadow = name_.Find("W_NameSh_00");
    auto *all = name_.Find("N_All"), *node = name_.Find("N_Name_00");
    if (!box || !window || !shadow || !all || !node) return;
    const float text_width = lyt::TextWidth(box, text, length);
    lyt::SetSize(&box->pane, text_width + 1, box->pane.height); // 箱の幅で折り返すので、少しだけ広く取る
    CALL(nwlyt_TextBox_SetString)(box, text, 0, length);
    const float width = text_width + 32, height = window->height;
    lyt::SetSize(window, width, height);
    lyt::SetSize(shadow, width, shadow->height);
    // マスの上に置き、画面の左右へはみ出す分だけ窓をずらす。
    const unsigned frame = cell / Cells;
    const auto rect = CellRect(frame, cell % Cells);
    const float x = (rect.left + rect.right) * 0.5f + Shift(frame) - 160, y = 120 - (rect.top + rect.bottom) * 0.5f;
    lyt::SetPosition(all, x, y + (rect.bottom - rect.top) * 0.5f + height * 0.5f - 2);
    const float half = (width + 5) * 0.5f;
    const float shift = x + half > 160 ? 160 - half - x : x - half < -160 ? -160 + half - x : 0;
    lyt::SetPosition(node, shift, node->translate[1]);
    if (name_shown_) return;
    name_in_.Bind(name_, "G_Name_00");
    name_shown_ = true;
}
void Window::Close(bool at_once) {
    slider_.Restore(slider_.Position()); // 滑っている途中なら、その場で止める
    HideName();
    closing_ = true;
    out_.Bind(frame_, "G_InOut", 0, ShapeOf(kind_).second_group);
    grid_out_.Bind(grid_, "G_InOut");
    if (!at_once) return;
    for (auto *anim : {&out_, &grid_out_}) {
        anim->Seek(anim->Last());
        anim->Hold();
    }
    for (auto &page : cells_) for (auto &cell : page) cell.Rest();
}

void Window::UpdateGrid(unsigned now) {
    constexpr unsigned Total = PageSlider::Frames * Cells;
    std::uint16_t wanted[Total]{};
    // 先に見えるマスを全部決める。見えなくなった枠は、描き終わるのを待ってから使い回す。
    for (unsigned i = 0; i < Total; ++i) {
        const unsigned f = i / Cells;
        const auto rect = CellRect(f, i % Cells);
        const auto *item = slider_.Visible(int(f)) ? ItemAt(i) : nullptr;
        if (item && rect.right + Shift(f) + IconOverhang > GridArea.left && rect.left + Shift(f) - IconOverhang < GridArea.right)
            wanted[i] = item->icon;
    }
    for (unsigned s = 0; s < RoomIcons::Slots; ++s) {
        auto &slot = slots_[s];
        if (slot.cell < 0 || wanted[slot.cell] == slot.icon) continue;
        lyt::SetVisible(&cell_icon_[slot.cell / int(Cells)][slot.cell % int(Cells)]->pane, false);
        slot = {-1, 0, false, now};
        icons_.Want(s, 0);
    }
    for (unsigned f = 0; f < PageSlider::Frames; ++f) {
        const bool shown = slider_.Visible(int(f));
        lyt::SetVisible(page_pane_[f], shown);
        lyt::SetPosition(page_pane_[f], slider_.X(int(f)), page_y_[f]);
        for (unsigned c = 0; c < Cells; ++c) lyt::SetVisible(cell_pane_[f][c], shown && ItemAt(f * Cells + c));
    }
    for (unsigned i = 0; i < Total; ++i) {
        auto *picture = cell_icon_[i / Cells][i % Cells];
        bool ready = false;
        if (wanted[i]) {
            unsigned pick = RoomIcons::Slots;
            for (unsigned s = 0; s < RoomIcons::Slots; ++s) if (slots_[s].cell == int(i)) { pick = s; break; }
            for (unsigned s = 0; s < RoomIcons::Slots && pick == RoomIcons::Slots; ++s)
                if (slots_[s].cell < 0 && now - slots_[s].retired >= RetireFrames) {
                    pick = s;
                    slots_[s] = {int(i), wanted[i], false, 0};
                }
            if (pick < RoomIcons::Slots) {
                auto &slot = slots_[pick];
                icons_.Want(pick, slot.icon);
                if (!slot.shown) { // 届くまでは隠しておく（前の絵を見せない）
                    const auto *pixels = icons_.Ready(pick, slot.icon);
                    slot.shown = pixels && lyt::SetTexture(picture, pixels, IconSize);
                }
                ready = slot.shown;
            }
        }
        lyt::SetVisible(&picture->pane, ready);
    }
}
void Window::StepMotions() {
    (closing_ ? out_ : in_).Step();
    loop_.Step();
    for (auto *anim : {&grid_in_, &grid_out_, &name_in_, &name_out_}) anim->Step();
    for (unsigned i = 0; i < tab_count_; ++i) tabs_[i].Step();
    for (unsigned i = 0; i < kind_count_; ++i) kind_buttons_[i].Step();
    back_.Step();
    for (auto &page : cells_) for (auto &cell : page) cell.Step();
    icons_.Poll(Flush);
}
void Window::Draw() {
    frame_.Commit(1);
    grid_.Commit(1);
    name_.Commit(1);
}
void Window::Detach() {
    for (auto *layout : {&frame_, &grid_, &name_}) layout->Detach();
}
#undef CALL
} // namespace gohan::game::room_catalog
