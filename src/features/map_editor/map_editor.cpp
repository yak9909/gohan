#include "features/map_editor/map_editor.hpp"
#include "core/files.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "features/map_editor/recent.hpp"
#include "features/map_editor/rules.hpp"
#include "features/map_editor/touch.hpp"
#include "game/building_shapes.hpp"
#include "game/drop.hpp"
#include "game/field_camera.hpp"
#include "game/field_items.hpp"
#include "game/field_share.hpp"
#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/item_names.hpp"
#include "game/pocket_items.hpp"
#include "game/terrain_town.hpp"
#include "game/town_buildings.hpp"
#include "game/villager_control.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/cursor_repeat.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "ui/pick_bar.hpp"
#include "ui/window_keys.hpp"
#include "world/fgobj_draw_hook.hpp"
#include "world/map_clones.hpp"
#include "world/unit_cursor.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace gohan::features::map_editor {
namespace {
namespace items = game::field_items;
namespace map = game::map;
namespace button = ui::input::button;
using rules::Mode;
using map::Part;

constexpr const char *Title = "マップエディター";
constexpr std::uint32_t TickMs = 16; // スライドパッドの押し続けの 1 ティック（公共事業エディターと同じ）
constexpr unsigned MaxTicks = 4;
constexpr unsigned RefreshFrames = 15;             // 置くアイテムの名前と、縮小している時の全部のマスを読み直す間隔
constexpr int RepeatFirst = 11, RepeatNext = 3;    // 「広さ」を押し続けた時の間（フレーム）。ゲームの矢印と同じ
enum class Phase { Closed, Loading, Open };

int owner_token;
core::input_block::Owner input_owner;
Phase phase = Phase::Closed;
unsigned load_id = 0;
bool wired = false, town_ready = false;
ui::native_panels::InputGate gate;
std::uint16_t previous = 0;
ui::CursorRepeat repeat;
std::uint32_t tick_at = 0;
Mode mode = Mode::Place;
int side = 1; // 実行範囲の一辺（閉じても覚えておく）
int level = rules::LevelCount - 1; // 倍率。閉じても覚えておく（下の 2 つも）
bool show_marks = true;
Recents recents;
bool recents_read = false, recents_changed = false;
rules::View view;
unsigned pad_run = 0; // スライドパッドを押し続けて動いた回数
rules::Bounds bounds;
bool no_item_told = false; // 1 回のタッチ・1 回の A で 1 回だけ知らせる
Touch touch;
// 建物のコマ（建物表の各建物の衝突判定のマス）。形を読み終えるたびに集め直す。
constexpr unsigned MaxBuildingCells = 512;
unsigned shapes_seen = 0;
std::vector<bool> houses; // 村のマスごとに、建物があるか
std::vector<map::Want> cells, shown; // 見える所のマスの中身と、選択・運んでいる物を重ねた物
std::vector<rules::Cell> written;    // 書いたマス。読み直す
rules::View cells_view;
unsigned frames = 0;
std::array<game::terrain::Mark, game::terrain::MaxMarks> marks{};
unsigned mark_count = 0;
std::int64_t label_id = -2;
std::string label;
// 画面のボタンに触れている指。地図の上で始まった指は Touch が受ける。
struct Finger {
    enum class Kind : std::uint8_t { None, Map, Button, Ignored } kind = Kind::None;
    map::Hit held;
    bool inside = false;
    int count = 0;
} finger;
bool bag = false; // 持ち物を開いている
bool share_told = false; // 相手に伝え終わるまでの長さを知らせた
ui::MapPanel &Panel() { return ui::native_panels::Map(); }
map::Board &Board() { return Panel().Content(); }
// 判断の種類（rules::Chip）と、画面のコマ・ボタンの番号は同じ並び。
static_assert(unsigned(rules::Chip::Building) == map::Building && unsigned(rules::Chip::Count) == map::Kinds &&
              unsigned(rules::Chip::Design) == map::Design && unsigned(rules::Chip::Item) == map::Weed);
static_assert(unsigned(Mode::Count) == unsigned(Part::Close) && unsigned(Mode::Pick) == unsigned(Part::Pick) && unsigned(Mode::Select) == unsigned(Part::Select));
static_assert(rules::MapW == map::Width && rules::MapH == map::Height && rules::TilesX == map::CellsX && rules::TilesY == map::CellsY);
static_assert(Recents::Size == map::Recent);

// 通知の受け渡しは 1 枠。満杯で送れなかった物は 1 つだけ持ち越して、次のフレームで出し直す。
menu::Notice pending{};
bool has_pending = false;
void Notify(const char *text, bool red = false) {
    menu::Notice n{};
    std::snprintf(n.title, sizeof(n.title), "%s", Title);
    std::snprintf(n.message, sizeof(n.message), "%s", text);
    n.red = red;
    if (!menu::PostNotice(n) && !has_pending) { pending = n; has_pending = true; }
}
void FlushNotice() { if (has_pending && menu::PostNotice(pending)) has_pending = false; }

constexpr auto DropItem = static_cast<menu::u16>(menu::MenuId::ItemsDropItem);
constexpr auto DropFlags = static_cast<menu::u16>(menu::MenuId::ItemsDropFlags);
// 配置するアイテム（メニューの「ドロップアイテム」と同じ値）。0x7FFF を越える値は未設定。
bool PlaceItem(std::uint16_t &id) {
    menu::s32 value = 0;
    if (!menu::ReadSetting(DropItem, value) || value < 0 || value > 0x7FFF) return false;
    id = std::uint16_t(value);
    return true;
}
// 置くアイテムを替える（スポイト・持ち物）。
bool ChangeItem(std::uint16_t id, menu::s32 flags) {
    menu::s32 previous_flags;
    if (!menu::ReadSetting(DropFlags, previous_flags) || !menu::WriteSetting(DropFlags, flags)) {
        Notify("配置するフラグを変えられません", true);
        return false;
    }
    if (menu::WriteSetting(DropItem, id)) return true;
    menu::WriteSetting(DropFlags, previous_flags);
    Notify("配置するアイテムを変えられません（メニューの「ドロップアイテム」を確かめてください）", true);
    return false;
}
bool NameOf(std::uint16_t id, char *out, std::size_t capacity) {
    if (game::items::SharedNames().NameUtf8(id, out, capacity)) return true;
    out[0] = '\0';
    return false;
}

// 住民が代わりに置く分（開発版だけ）。まだ置いていなくても、エディターの中では置いた物として扱う。
#ifdef GOHAN_DEV
bool Planned(int x, int y, std::uint32_t &value) { return game::villager::Planned(x, y, value); }
bool PlaceByVillager(int x, int y, std::uint32_t value) { return game::villager::PlaceFor(x, y, value); }
void Unplan(int x, int y) { game::villager::Unplan(x, y); }
#else
bool Planned(int, int, std::uint32_t &) { return false; }
bool PlaceByVillager(int, int, std::uint32_t) { return false; }
void Unplan(int, int) {}
#endif
// ドロップ方法を選んでいる時は、演出が終わるまでマスに入らない。その間も、置いた物として扱う。
bool ReadCell(int x, int y, std::uint32_t &value) { return Planned(x, y, value) || game::drop::Planned(x, y, value) || items::Read(x, y, value); }

// ゲームに触る所（タッチと A の流れが使う）。
class EditorWorld final : public World {
  public:
    bool Item(int x, int y, std::uint32_t &value) override { return ReadCell(x, y, value); }
    void BeginStroke() override { no_item_told = false; }
    // 配置: 空きのマスにだけ置く。
    void Place(int x, int y) override {
        std::uint32_t value;
        const bool planned = Planned(x, y, value) || game::drop::Planned(x, y, value), waiting = planned && !game::drop::UnderTree(x, y);
        if (!planned && !items::Read(x, y, value)) return;
        const bool full = !rules::IsEmpty(value);
        if (full && (waiting || !game::drop::Overlap())) return; // 物のあるマスには、「重ねて置ける」の時だけ置く
        std::uint16_t id;
        if (!PlaceItem(id)) {
            if (!no_item_told) { no_item_told = true; Notify("配置するアイテムをメニューかスポイトで選んでください", true); }
            return;
        }
        const bool nothing = rules::IsEmpty(id); // 空（7FFE）は、演出を出してマスを空にする
        const int flags = game::drop::Flags();
        const auto placed = game::drop::ItemValue(id, flags);
        written.push_back({x, y});
        if (!nothing && recents.Use({id, flags})) recents_changed = true;
        if (!nothing && !full && PlaceByVillager(x, y, placed)) return;
        if (game::drop::Place(x, y, id, flags)) return;
        if (nothing) { if (full) Erase(x, y); }
        else if (full) { if (value != placed) Put(x, y, placed); }
        else if (game::drop::FlagsSpecified(flags)) Put(x, y, placed);
        else if (items::Place(x, y, id)) game::field_share::Placed(x, y, id);
    }
    void Erase(int x, int y) override {
        written.push_back({x, y});
        Unplan(x, y);
        const bool moving = game::drop::Forget(x, y);
        std::uint32_t value;
        if (items::Read(x, y, value) && items::Erase(x, y)) game::field_share::Erased(x, y, value, moving);
    }
    void Put(int x, int y, std::uint32_t value) override {
        written.push_back({x, y});
        game::drop::Forget(x, y);
        if (items::Put(x, y, value)) game::field_share::Placed(x, y, value);
    }
    // スポイト: そのマスの物を配置するアイテムにして、配置モードへ。
    void Pick(int x, int y) override {
        std::uint32_t value;
        if (!ReadCell(x, y, value) || rules::IsEmpty(value)) return;
        const auto id = rules::PickValue(value);
        const auto flags = game::drop::ItemFlags(value);
        if (!ChangeItem(id, flags)) return;
        mode = Mode::Place;
        char name[64], text[96];
        NameOf(id, name, sizeof(name));
        std::snprintf(text, sizeof(text), "配置: %04X %s (フラグ %04X)", unsigned(id), name, unsigned(flags));
        Notify(text);
    }
    void ShowNameAtPoint(int x, int y, int px, int py) override {
        std::uint32_t value;
        if (!ReadCell(x, y, value)) { Board().HideName(); return; }
        Board().ShowNameAtPoint(x, y, value, px, py);
    }
    void ShowName(int x, int y) override {
        std::uint32_t value;
        if (!ReadCell(x, y, value)) { Board().HideName(); return; }
        Board().ShowName(x, y, value);
    }
    void HideName() override { Board().HideName(); }
    void Sound(std::uint32_t id) override { game::sound::Play(id); }
    void PitchedSound(std::uint32_t id, float world_x) override { game::sound::PlayPitched(id, world_x); }
    void OpenList(int x, int y) override { Board().OpenList(x, y); }
    bool ListBusy() override { return Board().ListBusy(); }
    void CloseList() override { Board().CloseList(); }
} world;

// カメラの目標 = 真ん中のマス。高さはそのマスの地面、見る位置だけ 1 マス南。
void CameraTarget(float (&out)[3]) {
    const float centre[3] = {32.0f * (float(view.at.x) + .5f), 0.0f, 32.0f * (float(view.at.y) + .5f)};
    out[0] = centre[0];
    out[1] = reinterpret_cast<float (*)(const float *, unsigned)>(game::generated::Field_GetGroundHeightAtWorld_addr)(centre, 0);
    out[2] = centre[2] + 32.0f;
}

// 色（0x00BBGGRR）を R・G・B から。
constexpr std::uint32_t Rgb(std::uint32_t r, std::uint32_t g, std::uint32_t b) { return r | g << 8 | b << 16; }
// 上画面のカーソル（モードごとの色）。配置は色を混ぜない。
game::material::Colour CursorColour() {
    switch (mode) {
    case Mode::Erase: return {Rgb(0xFF, 0x00, 0x00), 0xE0};
    case Mode::Select: return {Rgb(0x60, 0xB0, 0xFF), 0xB0};
    case Mode::Pick: return {Rgb(0x00, 0x20, 0xFF), 0xE0};
    default: return {};
    }
}
// 持ち上げた物の行き先（真ん中のマスの周りの物だけ、上画面のカーソルの上限まで）。
std::vector<rules::Cell> destinations;
rules::View3D Current() {
    rules::View3D v;
    v.mode = mode; v.at = view.at;
    v.finger = touch.Finger(v.finger_cell);
    v.dragging = touch.Dragging();
    v.name = Board().NameShown(v.name_cell.x, v.name_cell.y);
    v.selection = mode == Mode::Select && touch.ShownSelection(v.selected);
    v.mask = touch.Mask();
    v.center = touch.CenterShown() && !bag; v.side = rules::RangeSide(side, mode);
    destinations.clear();
    v.carrying = touch.Carrying() != Touch::Carry::None;
    if (v.carrying) {
        int ox, oy;
        touch.CarryOffset(view, ox, oy);
        for (const auto &c : touch.CarriedItems()) {
            if (destinations.size() >= rules::MaxCursor) break;
            if (rules::NearView(view.at, c.x + ox, c.y + oy)) destinations.push_back({c.x + ox, c.y + oy});
        }
        v.destinations = destinations.data();
        v.destination_count = unsigned(destinations.size());
    }
    return v;
}
world::UnitCursor::Position CellPosition(rules::Cell c) { return {float(32 * c.x + 16), std::nanf(""), float(32 * c.y + 16)}; }
// 上画面のカーソル。実行範囲の真ん中以外は薄く、マイデザインのマスはもう少し薄く（マイデザインを見せつつ真ん中を見分ける）。
void PublishCursor() {
    rules::CursorCell cells[rules::MaxCursor];
    const unsigned n = rules::CursorCells(Current(), cells, rules::MaxCursor);
    std::vector<world::UnitCursor::Position> positions(n);
    std::vector<std::uint8_t> dims(n);
    for (unsigned i = 0; i < n; ++i) {
        positions[i] = CellPosition(cells[i].cell);
        std::uint32_t value;
        const bool design = items::Read(cells[i].cell.x, cells[i].cell.y, value) && (value & 0x7FFFu) == rules::MyDesignItem;
        dims[i] = design ? rules::DesignDims(cells[i].dims) : cells[i].dims;
    }
    // マイデザインより上・ほかの村の物体より下。
    world::UnitCursor::Desired(&owner_token, true, positions, CursorColour(), true, dims);
}
// 上画面の村の物体の色付け（スポイト = 青、配置 = 白、ほか = 赤）。材質は書き換えず、描く時だけ色を混ぜる。
std::uint8_t tint_kinds[rules::TilesX * rules::TilesY];
void PublishTint() {
    static const world::FgobjDrawHook::Colour colours[3] = {
        {Rgb(0xFF, 0x40, 0x40), 150}, {Rgb(0x20, 0x60, 0xFF), 80}, {Rgb(0xFF, 0xFF, 0xFF), 40}};
    const auto v = Current();
    std::memset(tint_kinds, 0, sizeof(tint_kinds));
    // 色を付けうるマスを囲む四角（指・名前・実行範囲・選択）だけを見る。
    rules::Rect area = rules::CenterRange(view.at, v.side);
    if (v.finger) area = rules::Bounding(area, {v.finger_cell.x, v.finger_cell.y, v.finger_cell.x, v.finger_cell.y});
    if (v.name) area = rules::Bounding(area, {v.name_cell.x, v.name_cell.y, v.name_cell.x, v.name_cell.y});
    if (v.selection) area = rules::Bounding(area, v.selected);
    bool any = false;
    for (int y = std::max(area.y0, 0); y <= std::min(area.y1, rules::TilesY - 1); ++y)
        for (int x = std::max(area.x0, 0); x <= std::min(area.x1, rules::TilesX - 1); ++x) {
            const auto t = rules::TintAt(v, x, y);
            if (t == rules::Tint::None) continue;
            tint_kinds[y * rules::TilesX + x] = t == rules::Tint::Red ? 1 : t == rules::Tint::Blue ? 2 : 3;
            any = true;
        }
    world::FgobjDrawHook::Tint(&owner_token, any ? tint_kinds : nullptr, colours);
}
// 上画面の印: 真ん中のマスの周りの 7×7 のうち、中心から 5×5 の輪郭と中心を除いたマスに白い板（動いた時だけ置き直す）。
rules::Cell marks_at{-1, -1};
unsigned mark_failure_told = 0;
void PublishMarks() {
    if (!(marks_at == view.at)) {
        rules::Cell places[rules::Near * rules::Near];
        const unsigned n = rules::MarkCells(view.at, places);
        std::vector<world::UnitCursor::Position> plates(n);
        for (unsigned i = 0; i < n; ++i) plates[i] = CellPosition(places[i]);
        if (world::UnitCursor::Marks(&owner_token, plates, Rgb(0xFF, 0xFF, 0xFF), 50)) marks_at = view.at;
    }
    // 作れなかった時はカーソルは止めず、理由を 1 回だけ知らせる。
    const unsigned why = world::UnitCursor::Status().mark_failure;
    if (why && why != mark_failure_told) {
        mark_failure_told = why;
        char text[96];
        std::snprintf(text, sizeof(text), "上画面のマスの色を出せません（理由 %u）", why);
        Notify(text, true);
    }
}

map::Want ReadWant(int x, int y) {
    map::Want w;
    w.house = houses[std::size_t(y * rules::TilesX + x)];
    if (!ReadCell(x, y, w.value) || rules::IsEmpty(w.value)) { w.value = map::NoItem; return w; }
    const unsigned category = items::Category(w.value);
    w.kind = std::uint8_t(rules::Classify(w.value, category, items::IsFlower(category)));
    return w;
}
// 見える所のマス。縮小している時は数が多いので、書いたマスだけをすぐ読み、全部は間を空けて読む。
void ReadCells() {
    bool all = cells_view.left != view.left || cells_view.top != view.top || cells_view.tile != view.tile || cells.empty() || view.tile >= map::IconTile || frames % RefreshFrames == 0;
    if (shapes_seen != game::shapes::Revision()) {
        shapes_seen = game::shapes::Revision();
        static items::Cell places[MaxBuildingCells];
        const unsigned count = items::BuildingCells(places, MaxBuildingCells);
        houses.assign(std::size_t(rules::TilesX * rules::TilesY), false);
        for (unsigned i = 0; i < count; ++i) houses[std::size_t(places[i].y * rules::TilesX + places[i].x)] = true;
        all = true;
    }
    if (all) {
        cells.resize(std::size_t(view.cols * view.rows));
        for (int j = 0; j < view.rows; ++j) for (int i = 0; i < view.cols; ++i) cells[std::size_t(j * view.cols + i)] = ReadWant(view.left + i, view.top + j);
    } else for (const auto c : written) if (view.Has(c.x, c.y)) cells[std::size_t((c.y - view.top) * view.cols + c.x - view.left)] = ReadWant(c.x, c.y);
    written.clear();
    cells_view = view;
}
// 範囲選択の中の物は、選んだ見た目にする。運んでいる間は行き先に出し、移動なら元のマスには出さない。
void CollectCells() {
    ReadCells();
    shown = cells;
    const auto at = [](int x, int y) -> map::Want & { return shown[std::size_t((y - view.top) * view.cols + x - view.left)]; };
    if (mode == Mode::Select)
        for (int y = view.top; y < view.top + view.rows; ++y) for (int x = view.left; x < view.left + view.cols; ++x) {
            if (!touch.Selected(x, y)) continue;
            auto &w = at(x, y);
            if (touch.Moving()) w.value = map::NoItem;
            else w.chosen = !rules::IsEmpty(w.value);
        }
    if (touch.Carrying() != Touch::Carry::None) {
        int ox, oy;
        touch.CarryOffset(view, ox, oy);
        for (const auto &c : touch.CarriedItems()) {
            const int x = c.x + ox, y = c.y + oy;
            if (!view.Has(x, y)) continue;
            const unsigned category = items::Category(c.value);
            auto &w = at(x, y);
            w.value = c.value;
            w.kind = std::uint8_t(rules::Classify(c.value, category, items::IsFlower(category)));
            w.chosen = true;
        }
    }
    Board().SetCells(shown);
}
// 上画面の移動の複製: 運んでいる間、行き先が真ん中のマスの周りの物（最大 128）。元のマスに村の物体があればその見た目。
std::vector<game::map_clones::Clone> clones;
void PublishClones() {
    clones.clear();
    if (touch.Carrying() != Touch::Carry::None) {
        int ox, oy;
        touch.CarryOffset(view, ox, oy);
        for (const auto &c : touch.CarriedItems()) {
            if (clones.size() >= game::map_clones::MaxClones) break;
            const int x = c.x + ox, y = c.y + oy;
            if (!rules::NearView(view.at, x, y)) continue;
            clones.push_back({c.value, std::uint8_t(x), std::uint8_t(y), std::uint8_t(c.x), std::uint8_t(c.y)});
        }
    }
    world::MapClones::Show(&owner_token, clones);
}
// 画面へ渡す今の状態。
void Publish() {
    map::View v;
    v.tile = view.tile; v.left = view.left; v.top = view.top;
    v.at_x = view.at.x; v.at_y = view.at.y;
    v.side = rules::RangeSide(side, mode);
    v.range = touch.CenterShown();
    v.marks = marks;
    v.mark_count = mark_count;
    v.show_marks = show_marks;
    v.mode = unsigned(mode);
    v.size = side;
    v.larger = level + 1 < rules::LevelCount;
    v.smaller = level > 0;
    if (finger.kind == Finger::Kind::Button && finger.inside) v.pressed = finger.held;
    std::uint16_t id = 0;
    const bool set = PlaceItem(id);
    const int flags = game::drop::Flags();
    if (set) v.item = game::drop::ItemValue(id, flags);
    if (const std::int64_t now = set ? id : -1; now != label_id || frames % RefreshFrames == 0) { // 名前の表を読み終えた時のため、引き直す
        label_id = now;
        char name[64];
        if (!set) std::snprintf(name, sizeof(name), "未設定");
        else if (!NameOf(id, name, sizeof(name))) std::snprintf(name, sizeof(name), "%04X", unsigned(id));
        label = name;
    }
    v.name = label;
    v.bag = bag;
    v.slots.fill(map::NoItem);
    if (bag) {
        const auto list = recents.List();
        for (std::size_t i = 0; i < list.size(); ++i) {
            v.slots[i] = game::drop::ItemValue(std::uint16_t(list[i].id), list[i].flags);
            if (set && v.chosen < 0 && list[i].id == id && list[i].flags == flags) v.chosen = int(i);
        }
        std::array<std::uint32_t, map::Pocket> pocket;
        if (game::items::ReadPocket(pocket)) std::copy(pocket.begin(), pocket.end(), v.slots.begin() + map::Recent);
        for (unsigned i = map::Recent; set && i < map::Slots && v.chosen < 0; ++i)
            if (!rules::IsEmpty(v.slots[i]) && rules::PickValue(v.slots[i]) == id && int(game::drop::ItemFlags(v.slots[i])) == flags) v.chosen = int(i);
    }
    Board().Set(v);
}
// スポイトの長押しの進み具合のバー（6 フレーム目から）。
void DrawPickBar() {
    int px = 0, py = 0;
    const float progress = phase == Phase::Open ? touch.Progress(px, py) : -1.0f;
    ui::pick_bar::Show(progress, px, py);
}

// 範囲の枠を今の選択に合わせる（運んでいる間は行き先）。
void UpdateFrame() {
    rules::Cell a, b;
    bool markers = false;
    const bool frame = mode == Mode::Select && touch.Frame(view, a, b, markers);
    Board().SetFrame(frame, a.x, a.y, b.x, b.y, markers);
}

void Look(rules::Cell at) { view = rules::MakeView(rules::Clamp(bounds, at), level); }

// 最近使ったアイテムの控え（本体ごと）。
bool RecentPath(char (&path)[128]) { return core::files::TitlePath(path, sizeof(path), "recent_items.bin"); }
void SaveRecents() {
    if (!recents_changed) return;
    struct Save { std::vector<std::uint8_t> data; };
    auto save = std::unique_ptr<Save>(new (std::nothrow) Save{recents.Save()});
    const auto work = [](void *p) {
        char path[128];
        if (RecentPath(path)) core::files::WriteChecked(path, static_cast<Save *>(p)->data);
    };
    const auto free = [](void *p) { delete static_cast<Save *>(p); };
    if (!save || !core::jobs::Submit({save.get(), work, free, free})) return; // 次に閉じる時にもう一度
    save.release();
    recents_changed = false;
}

void StopVisuals() {
    game::field_camera::Release(&owner_token);
    world::UnitCursor::Desired(&owner_token, false, {});
    world::UnitCursor::Release(&owner_token);
    world::FgobjDrawHook::ClearTint(&owner_token);
    world::MapClones::Hide(&owner_token); // 体とヒープは数フレーム後に返す
    // 運んでいた物は元のマスへ戻して見せる（何も書いていないので、見た目を元に戻すだけ）。一覧は退場の間に画面が閉じる。
    if (touch.Carrying() != Touch::Carry::None) {
        touch.CancelCarry();
        CollectCells();
        UpdateFrame();
    }
    Board().Retire();
    Panel().Close(); // 退場の後に片付けて下画面を返す
    touch.Reset();
    finger = {};
    bag = false;
    phase = Phase::Closed;
    DrawPickBar();
    SaveRecents();
}

// 屋外にいて、カメラとカーソルを借りられるか。だめなら理由を知らせる。
menu::Result Check(unsigned &px, unsigned &py) {
    if (!town_ready) { Notify("この版では使えません", true); return menu::Result::Unsupported; }
    if (phase != Phase::Closed || !Panel().Drained()) { Notify("前回の片付けが終わっていません。もう一度入れ直してください", true); return menu::Result::Busy; }
    if (ui::bottom_screen_lease::Status().stopping) { Notify("下画面を使えません", true); return menu::Result::Unsupported; }
    if (!game::field_camera::Available()) { Notify("カメラを動かせません（ほかの改造と重なっていないか）", true); return menu::Result::Unsupported; }
    if (!game::town::PlayerTile(px, py)) { Notify("村の屋外で使ってください", true); return menu::Result::NotReady; }
    return menu::Result::Ok;
}
struct Job {
    std::shared_ptr<map::Assets> assets;
    unsigned id;
    bool read_recents;
    core::files::Buffer saved; // 最近使ったアイテムの控え
};
void Loaded(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    if (job->read_recents && !recents_read) {
        recents_read = true;
        if (job->saved) recents.Load({job->saved.data.get(), job->saved.size});
    }
    if (phase != Phase::Loading || job->id != load_id) return; // 待つ間に閉じた
    phase = Phase::Closed;
    if (job->assets->failure) { Notify(job->assets->failure, true); return; }
    unsigned px, py;
    if (Check(px, py) != menu::Result::Ok) return;
    if (!world::UnitCursor::Acquire(&owner_token)) { Notify("グリッドカーソルを先に止めてください", true); return; }
    int ax0, ay0, ax1, ay1;
    bounds = items::Acres(ax0, ay0, ax1, ay1) ? rules::BoundsFromAcres(ax0, ay0, ax1, ay1) : rules::Bounds{};
    Look({int(px), int(py)});
    if (!game::field_camera::Acquire(&owner_token, CameraTarget, false)) {
        world::UnitCursor::Release(&owner_token);
        Notify("カメラはほかの画面が使っています", true);
        return;
    }
    // 村にある建物の形を先に読み始める（読み終えるたびにコマを集め直す）。
    game::town::Slot slots[game::town::Slots];
    if (game::town::ReadSlots(slots))
        for (const auto &s : slots) if (game::town::rules::IsBuilding(s.id)) game::shapes::Preload(s.id);
    shapes_seen = game::shapes::Revision() - 1;
    mark_count = game::terrain::Marks(marks);
    mode = Mode::Place;
    no_item_told = bag = false;
    touch.Reset();
    finger = {};
    repeat.Reset();
    tick_at = ui::input::NowMs();
    frames = pad_run = 0;
    label_id = -2;
    cells.clear();
    phase = Phase::Open;
    Board().Prepare(job->assets);
    CollectCells();
    Board().SetFrame(false, 0, 0, 0, 0, false);
    Publish();
    Panel().Open();
    marks_at = {-1, -1};
    mark_failure_told = 0;
    PublishCursor();
    PublishMarks();
}

bool Wire() {
    if (wired) return true;
    town_ready = game::terrain::WireTown();
    map::Board::Wire(); // 使えない版では、ふつうの品もコマで出す
    wired = core::input_block::Global().Acquire("map editor", input_owner) == core::input_block::Result::Ok;
    return wired;
}
void Shutdown() {
    if (phase == Phase::Open) StopVisuals();
    phase = Phase::Closed;
    if (wired) core::input_block::Global().Release(input_owner);
    wired = false;
}

menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    unsigned px, py;
    if (const auto r = Check(px, py); r != menu::Result::Ok) return r;
    auto assets = std::make_shared<map::Assets>();
    if (!game::terrain::Read(assets->map)) { Notify("村の地形を読めませんでした", true); return menu::Result::Failed; }
    for (unsigned i = 0; i < game::terrain::Cells; ++i) assets->names[i] = game::terrain::Name(assets->map[i]);
    game::items::SharedNames().Request();
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job{std::move(assets), ++load_id, !recents_read, {}});
    const auto work = [](void *p) {
        auto &j = *static_cast<Job *>(p);
        map::Load(*j.assets);
        char path[128];
        if (j.read_recents && RecentPath(path)) j.saved = core::files::ReadChecked(path, 256);
    };
    if (!job || !core::jobs::Submit({job.get(), work, Loaded, [](void *p) { delete static_cast<Job *>(p); }})) return menu::Result::Busy;
    job.release();
    phase = Phase::Loading;
    // 開いた時に押していたボタンとタッチは、離すまで使わない。
    gate.Filter(ui::input::Read(), true);
    previous = 0;
    core::input_block::Global().Set(input_owner, {core::input_block::group::Everything, 0}); // プレイヤーとゲームの入力を止める
    Notify("読み込んでいます");
    return menu::Result::Ok;
}
void Close() {
    if (phase == Phase::Open) StopVisuals();
    phase = Phase::Closed;
    if (wired) core::input_block::Global().Set(input_owner, {0, 0});
}

void Resize(bool grow) {
    const int next = rules::StepRange(side, grow);
    sound::Play(next == side ? sound::Invalid : sound::KeyMove);
    side = next;
}
void Zoom(int step) {
    const int next = std::clamp(level + step, 0, rules::LevelCount - 1);
    sound::Play(next == level ? sound::Invalid : sound::Decide);
    level = next;
    Look(view.at);
}
void Switch(Mode next) {
    if (next != mode) sound::Play(sound::SelectOn);
    mode = next;
}
void OpenBag(bool open) {
    if (open && touch.Carrying() != Touch::Carry::None) { sound::Play(sound::Invalid); return; } // 運んでいる途中は、先に置く
    sound::Play(open ? sound::Decide : sound::Cancel);
    bag = open;
    Board().HideName();
}
// 持ち物の穴を押した。空きなら何もしない。
void Choose(int slot) {
    std::uint32_t id;
    menu::s32 flags;
    if (slot < int(map::Recent)) {
        const auto list = recents.List();
        if (std::size_t(slot) >= list.size()) return;
        id = list[std::size_t(slot)].id; flags = list[std::size_t(slot)].flags;
    } else {
        std::array<std::uint32_t, map::Pocket> pocket;
        if (!game::items::ReadPocket(pocket)) return;
        const auto value = pocket[std::size_t(slot) - map::Recent];
        if (rules::IsEmpty(value)) return;
        id = rules::PickValue(value); flags = game::drop::ItemFlags(value);
    }
    if (!ChangeItem(std::uint16_t(id), flags)) return;
    sound::Play(sound::Decide);
    bag = false;
    mode = Mode::Place;
}
// ボタンを離して決まった。false を返すと閉じる。
bool Activate(map::Hit hit) {
    switch (hit.part) {
    case Part::Place: case Part::Erase: case Part::Select: case Part::Pick: Switch(Mode(hit.part)); break;
    case Part::Close: sound::Play(sound::Cancel); return false;
    case Part::Marks:
        show_marks = !show_marks;
        sound::Play(show_marks ? sound::SelectOn : sound::SelectOff);
        break;
    case Part::ZoomOut: case Part::ZoomIn: Zoom(hit.part == Part::ZoomIn ? 1 : -1); break;
    case Part::Item: OpenBag(!bag); break;
    case Part::Slot: Choose(hit.slot); break;
    default: break;
    }
    return true;
}
// 画面のボタンの指。地図の上で始まった指は Touch に任せる。false を返すと閉じる。
bool StepButtons(const ui::input::Snapshot &pad, bool list) {
    using Kind = Finger::Kind;
    const auto repeats = [](Part part) { return part == Part::Smaller || part == Part::Larger; };
    if (!pad.touching) {
        const auto last = finger;
        finger = {};
        return last.kind == Kind::Button && last.inside && !repeats(last.held.part) ? Activate(last.held) : true;
    }
    const bool moving = !Board().Live() || Board().BagMoving(); // 出入りの途中は受け付けない
    const auto under = map::HitTest(pad.x, pad.y, bag);
    if (finger.kind == Kind::None) {
        const bool map = under.part == Part::Map || under.part == Part::None;
        finger.kind = list || moving || (bag && map) ? Kind::Ignored : map ? Kind::Map : Kind::Button;
        finger.held = under;
    }
    if (finger.kind != Kind::Button) return true;
    const bool on = under == finger.held, entered = on && !finger.inside;
    finger.inside = on;
    if (!on || !repeats(finger.held.part)) return true;
    if (entered) { finger.count = RepeatFirst; Resize(finger.held.part == Part::Larger); }
    else if (--finger.count <= 0) { finger.count = RepeatNext; Resize(finger.held.part == Part::Larger); }
    return true;
}
// スライドパッド。押し続けは公共事業エディターと同じ。縮小している時は、押し続けると大きく動く。
void StepPad(const ui::input::Snapshot &pad) {
    const std::uint32_t now = ui::input::NowMs();
    unsigned ticks = (now - tick_at) / TickMs;
    if (ticks > MaxTicks) { ticks = MaxTicks; tick_at = now; }
    else tick_at += ticks * TickMs;
    if (!pad.pad) pad_run = 0;
    for (unsigned i = 0; i < ticks; ++i) {
        const std::uint32_t fire = repeat.Step(bag ? 0 : pad.pad);
        if (!fire) continue;
        const int step = pad_run++ ? std::max(1, 8 / view.tile) : 1;
        const auto way = [&](std::uint32_t plus, std::uint32_t minus) { return (int((fire & plus) != 0) - int((fire & minus) != 0)) * step; };
        Look({view.at.x + way(ui::CursorRepeat::Right, ui::CursorRepeat::Left), view.at.y + way(ui::CursorRepeat::Down, ui::CursorRepeat::Up)});
    }
}
// 通信中に広い範囲を変えると、相手へ伝え終わるまで時間がかかり、その間は次のドロップの演出も始まらない。
void TellShare() {
    constexpr unsigned Long = 5; // 秒
    const unsigned seconds = game::field_share::SecondsLeft();
    if (!seconds) share_told = false;
    if (seconds < Long || share_told) return;
    share_told = true;
    char text[96];
    std::snprintf(text, sizeof(text), "相手の画面に反映し終わるまで、約 %u 秒かかります", seconds);
    Notify(text);
}
bool StepOpen(const ui::input::Snapshot &pad, std::uint16_t pressed) {
    ++frames;
    if (pressed & button::B) {
        if (!bag) return false;
        OpenBag(false);
        pressed = std::uint16_t(pressed & ~button::B);
    }
    if (const auto why = game::field_camera::LostReason(); why != game::field_camera::Lost::None) {
        Notify(why == game::field_camera::Lost::LeftVillage ? "村の屋外を離れたので止めました"
               : why == game::field_camera::Lost::Foreign  ? "カメラの関数がほかの改造で書き換わっています"
                                                          : "カメラが取れません", true);
        return false;
    }
    if (const char *why = Board().Failure(); *why) { Notify(why, true); return false; }
    // 範囲の一覧が出ている間: 十字・A・B は一覧へ渡し、ゲームのタッチは止めない（一覧はゲームのタッチで動く）。
    // ボタン・L/R・十字上下のモード・A・Y は使わない。スライドパッドは地図を動かす。
    const bool list = Board().ListBusy();
    StepPad(pad);
    if (!StepButtons(pad, list)) return false;
    Board().Look(view.tile, view.left, view.top);
    Board().SetListKeys(list ? ui::WindowKeys(pad) : map::Board::ListKeys{});
    core::input_block::Global().Set(input_owner, {core::input_block::group::Everything & ~(list ? core::input_block::part::Touch : 0u), 0});
    // L / R: 実行範囲（スポイトは 1×1 のまま変えない）。
    if (!list && mode != Mode::Pick && (pressed & (button::L | button::R))) Resize((pressed & button::R) != 0);
    // 十字上下でモードを巡回する。
    if (!list && !bag && (pressed & (button::Up | button::Down))) Switch(rules::Cycle(mode, (pressed & button::Down) != 0));
    // 範囲選択を離れたら、音を出さずに一覧を閉じ、運ぶのをやめ、選択を解く。
    if (mode != Mode::Select) touch.LeaveSelect(world);
    // 一覧で決まった行（取消・窓の外のタッチは来ない）。
    if (const int row = Board().TakeListDecision(); row >= 0 && mode == Mode::Select) touch.RunListAction(row, view, world);
    // 地図のタッチ（毎フレーム 1 点）。一覧が出ている間は Touch が点を使わない。
    touch.Step({mode, view, pad.touching, pad.x, pad.y, finger.kind != Finger::Kind::Map}, world);
    const bool usable = !list && !bag;
    if (usable && (pressed & button::Y)) world.Pick(view.at.x, view.at.y); // 真ん中のマス（すぐ）
    if (!bag) touch.Center(mode, view, side, usable && (pressed & button::A) != 0, usable && (pad.buttons & button::A) != 0, world);
    // 名前を出している物が無くなったら隠す。
    int x, y;
    std::uint32_t value;
    if (Board().NameShown(x, y) && (!ReadCell(x, y, value) || rules::IsEmpty(value))) Board().HideName();
    TellShare();
    CollectCells();
    UpdateFrame();
    Publish();
    PublishCursor();
    PublishMarks();
    PublishTint();
    PublishClones();
    DrawPickBar();
    game::field_camera::Step();
    return true;
}
// false を返すと、メニューは画面を閉じた扱いにする（close は呼ばない）ので、ここで片付ける。
bool Step() {
    // メニューを開いている間はボタンを 0、タッチは離した扱い。
    const bool blocked = ui::native_panels::PanelInput().Blocked();
    const auto pad = gate.Filter(ui::input::Read(), blocked);
    if (blocked) finger = {}; // ボタンに触れたままメニューを開いた時は、離して決めた事にしない
    const std::uint16_t pressed = pad.buttons & ~previous;
    previous = pad.buttons;
    FlushNotice();
    const bool stay = phase == Phase::Loading ? !(pressed & button::B) : phase == Phase::Open && StepOpen(pad, pressed);
    if (!stay) Close();
    return stay;
}

const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::ItemsMapEditor, menu::Mode{.open = Open, .step = Step, .close = Close}),
};
const core::Feature feature{"map_editor", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace

const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::map_editor
