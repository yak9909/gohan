#include "features/map_editor/map_editor.hpp"
#include "core/input_block.hpp"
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
#include "world/fgobj_draw_hook.hpp"
#include "world/map_clones.hpp"
#include "world/unit_cursor.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace gohan::features::map_editor {
namespace {
namespace items = game::field_items;
namespace button = ui::input::button;
using rules::Mode;
using rules::View;

constexpr const char *Title = "マップエディター";
constexpr std::uint32_t TickMs = 16; // スライドパッドの押し続けの 1 ティック（公共事業エディターと同じ）
constexpr unsigned MaxTicks = 4;
constexpr unsigned LabelFrames = 15; // 下画面左上の箱の名前を引き直す間隔（名前の表を読み終えた時のため）

int owner_token;
core::input_block::Owner input_owner;
bool wired = false, running = false;
ui::native_panels::InputGate gate;
std::uint16_t previous = 0;
ui::CursorRepeat repeat;
std::uint32_t tick_at = 0;
Mode mode = Mode::Place;
int side = 1; // 実行範囲の一辺（閉じても覚えておく）
int vx = 0, vy = 0;
rules::Bounds bounds;
bool no_item_told = false; // 1 回のタッチ・1 回の A で 1 回だけ知らせる
Touch touch;
// 建物のコマ（建物表の各建物の衝突判定のマス）。形を読み終えるたびに集め直す。
constexpr unsigned MaxBuildingCells = 512;
items::Cell building_cells[MaxBuildingCells];
unsigned building_count = 0, shapes_seen = 0;
std::vector<game::MapBoard::Want> wants;
std::int32_t label_id = -2;
unsigned label_frames = 0;
ui::MapPanel &Panel() { return ui::native_panels::Map(); }
game::MapBoard &Board() { return Panel().Board(); }
// 判断の種類（rules::Chip）と盤面のコマの種類は同じ並び。
static_assert(unsigned(rules::Chip::Building) == game::MapBoard::Building && unsigned(rules::Chip::Count) == game::MapBoard::Kinds &&
              unsigned(rules::Chip::Design) == game::MapBoard::Design && unsigned(rules::Chip::Item) == game::MapBoard::Item);
static_assert(unsigned(Mode::Count) == game::MapModeList::Rows);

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
        if (!nothing && !full && PlaceByVillager(x, y, placed)) return;
        if (game::drop::Place(x, y, id, flags)) return;
        if (nothing) { if (full) Erase(x, y); }
        else if (full) { if (value != placed) Put(x, y, placed); }
        else if (game::drop::FlagsSpecified(flags)) Put(x, y, placed);
        else if (items::Place(x, y, id)) game::field_share::Placed(x, y, id);
    }
    void Erase(int x, int y) override {
        Unplan(x, y);
        const bool moving = game::drop::Forget(x, y);
        std::uint32_t value;
        if (items::Read(x, y, value) && items::Erase(x, y)) game::field_share::Erased(x, y, value, moving);
    }
    void Put(int x, int y, std::uint32_t value) override {
        game::drop::Forget(x, y);
        if (items::Put(x, y, value)) game::field_share::Placed(x, y, value);
    }
    // スポイト: そのマスの物を配置するアイテムにして、配置モードへ。
    void Pick(int x, int y) override {
        std::uint32_t value;
        if (!ReadCell(x, y, value) || rules::IsEmpty(value)) return;
        const auto id = rules::PickValue(value);
        const auto flags = game::drop::ItemFlags(value);
        menu::s32 previous_flags;
        if (!menu::ReadSetting(DropFlags, previous_flags) || !menu::WriteSetting(DropFlags, flags)) {
            Notify("配置するフラグを変えられません", true); return;
        }
        if (!menu::WriteSetting(DropItem, id)) {
            menu::WriteSetting(DropFlags, previous_flags);
            Notify("配置するアイテムを変えられません（メニューの「ドロップアイテム」を確かめてください）", true); return;
        }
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

float ViewCenter(int v) { return 32.0f * (float(v) + float(View) * 0.5f); }
// カメラの目標 = 盤面の中心。高さは中心のマスの地面、見る位置だけ 1 マス南。
void CameraTarget(float (&out)[3]) {
    const float centre[3] = {ViewCenter(vx), 0.0f, ViewCenter(vy)};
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
// 持ち上げた物の行き先（盤面の周りの物だけ、上画面のカーソルの上限まで）。
std::vector<rules::Cell> destinations;
rules::View3D Current() {
    rules::View3D v;
    v.mode = mode; v.vx = vx; v.vy = vy;
    v.finger = touch.Finger(v.finger_cell);
    v.dragging = touch.Dragging();
    v.name = Board().NameShown(v.name_cell.x, v.name_cell.y);
    v.selection = mode == Mode::Select && touch.ShownSelection(v.selected);
    v.mask = touch.Mask();
    v.center = touch.CenterShown(); v.side = rules::RangeSide(side, mode);
    destinations.clear();
    v.carrying = touch.Carrying() != Touch::Carry::None;
    if (v.carrying) {
        int ox, oy;
        touch.CarryOffset(vx, vy, ox, oy);
        for (const auto &c : touch.CarriedItems()) {
            if (destinations.size() >= rules::MaxCursor) break;
            if (rules::NearView(vx, vy, c.x + ox, c.y + oy)) destinations.push_back({c.x + ox, c.y + oy});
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
    rules::Rect area = rules::CenterRange(vx, vy, v.side);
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
// 上画面の印: 盤面の 7×7 のうち、中心から 5×5 の輪郭と中心を除いたマスに白い板（盤面を動かした時だけ置き直す）。
int marks_vx = -1, marks_vy = -1;
unsigned mark_failure_told = 0;
void PublishMarks() {
    if (vx != marks_vx || vy != marks_vy) {
        rules::Cell cells[View * View];
        const unsigned n = rules::MarkCells(vx, vy, cells);
        std::vector<world::UnitCursor::Position> marks(n);
        for (unsigned i = 0; i < n; ++i) marks[i] = CellPosition(cells[i]);
        if (world::UnitCursor::Marks(&owner_token, marks, Rgb(0xFF, 0xFF, 0xFF), 50)) { marks_vx = vx; marks_vy = vy; }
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

// 移動で持ち上げている物の元のマスか（運ぶ物は選択の中にしか無い）。
bool CarriedFrom(int x, int y) {
    if (!touch.Moving() || !touch.Selected(x, y)) return false;
    for (const auto &c : touch.CarriedItems()) if (c.x == x && c.y == y) return true;
    return false;
}
constexpr game::MapBoard::Look BoardLook(Touch::Look look) {
    return look == Touch::Look::Dropped ? game::MapBoard::Dropped : look == Touch::Look::Selected ? game::MapBoard::Selected : game::MapBoard::Plain;
}
// 盤面に出すコマ: 建物（衝突判定のマスごと）→ アイテム（建物の上に載っていても出す）→ 持ち上げたコマ（行き先のマス）。
// 範囲選択の中のアイテムは選択の見た目（置いた直後の 4 フレームは置いた直後）。移動の間は元のマスに出さない。
void CollectChips() {
    if (shapes_seen != game::shapes::Revision()) {
        shapes_seen = game::shapes::Revision();
        building_count = items::BuildingCells(building_cells, MaxBuildingCells);
    }
    wants.clear();
    for (unsigned k = 0; k < building_count; ++k) {
        const int x = building_cells[k].x, y = building_cells[k].y;
        if (x >= vx && y >= vy && x < vx + View && y < vy + View) wants.push_back({x, y, game::MapBoard::Building, game::MapBoard::Plain});
    }
    const bool selecting = mode == Mode::Select;
    for (int j = 0; j < View; ++j)
        for (int i = 0; i < View; ++i) {
            const int x = vx + i, y = vy + j;
            std::uint32_t value;
            if (!ReadCell(x, y, value) || rules::IsEmpty(value) || CarriedFrom(x, y)) continue;
            const unsigned category = items::Category(value);
            const auto kind = rules::Classify(value, category, items::IsFlower(category));
            const auto look = selecting ? BoardLook(touch.ItemLook(x, y)) : game::MapBoard::Plain;
            wants.push_back({x, y, std::uint8_t(kind), std::uint8_t(look)});
        }
    if (touch.Carrying() != Touch::Carry::None) {
        int ox, oy;
        touch.CarryOffset(vx, vy, ox, oy);
        for (const auto &c : touch.CarriedItems()) {
            const int x = c.x + ox, y = c.y + oy;
            if (x < vx || y < vy || x >= vx + View || y >= vy + View) continue;
            const unsigned category = items::Category(c.value);
            const auto kind = rules::Classify(c.value, category, items::IsFlower(category));
            wants.push_back({x, y, std::uint8_t(kind), game::MapBoard::Carried, true});
        }
    }
    Board().SetChips(wants, vx, vy, touch.CarryFrames(), touch.DropFrames());
}
// 上画面の移動の複製: 運んでいる間、行き先が盤面の周りの物（最大 128）。元のマスに村の物体があればその見た目。
std::vector<game::map_clones::Clone> clones;
void PublishClones() {
    clones.clear();
    if (touch.Carrying() != Touch::Carry::None) {
        int ox, oy;
        touch.CarryOffset(vx, vy, ox, oy);
        for (const auto &c : touch.CarriedItems()) {
            if (clones.size() >= game::map_clones::MaxClones) break;
            const int x = c.x + ox, y = c.y + oy;
            if (!rules::NearView(vx, vy, x, y)) continue;
            clones.push_back({c.value, std::uint8_t(x), std::uint8_t(y), std::uint8_t(c.x), std::uint8_t(c.y)});
        }
    }
    world::MapClones::Show(&owner_token, clones);
}
// 下画面左上の箱「配置: 名前」（未設定・名前が無ければ番号 4 桁）。
void UpdateLabel() {
    std::uint16_t id = 0;
    const std::int32_t now = PlaceItem(id) ? std::int32_t(id) : -1;
    if (now == label_id && ++label_frames % LabelFrames) return;
    label_id = now;
    char name[64], text[96];
    if (now < 0) std::snprintf(name, sizeof(name), "未設定");
    else if (!NameOf(id, name, sizeof(name))) std::snprintf(name, sizeof(name), "%04X", unsigned(id));
    std::snprintf(text, sizeof(text), "配置: %s", name);
    Board().SetLabel(text);
}
// スポイトの長押しの進み具合のバー（6 フレーム目から）。
void DrawPickBar() {
    int px = 0, py = 0;
    const float progress = running ? touch.Progress(px, py) : -1.0f;
    ui::pick_bar::Show(progress, px, py);
}

// 範囲の枠を今の選択に合わせる（運んでいる間は行き先）。
void UpdateFrame() {
    rules::Cell a, b;
    bool markers = false;
    const bool frame = mode == Mode::Select && touch.Frame(vx, vy, a, b, markers);
    Board().SetFrame(frame, a.x, a.y, b.x, b.y, markers);
}

void MoveView(int dx, int dy) {
    int x = vx + dx, y = vy + dy;
    rules::ClampView(bounds, x, y);
    vx = x; vy = y;
}

void StopVisuals() {
    game::field_camera::Release(&owner_token);
    world::UnitCursor::Desired(&owner_token, false, {});
    world::UnitCursor::Release(&owner_token);
    world::FgobjDrawHook::ClearTint(&owner_token);
    world::MapClones::Hide(&owner_token); // 体とヒープは数フレーム後に返す
    // 運んでいた物は元のマスへ戻して見せる（何も書いていないので、盤面のコマと枠を元に戻すだけ）。一覧は退場の間に盤面が閉じる。
    if (touch.Carrying() != Touch::Carry::None) {
        touch.CancelCarry();
        CollectChips();
        UpdateFrame();
    }
    Panel().Close(); // 退場のアニメの後に片付けて下画面を返す
    touch.Reset();
    running = false;
    DrawPickBar();
}

menu::Result Start() {
    unsigned px, py;
    if (!Panel().Drained()) { Notify("前回の片付けが終わっていません。もう一度入れ直してください", true); return menu::Result::Busy; }
    if (ui::bottom_screen_lease::Status().stopping) { Notify("下画面を使えません", true); return menu::Result::Unsupported; }
    if (!game::field_camera::Available()) { Notify("カメラを動かせません（ほかの改造と重なっていないか）", true); return menu::Result::Unsupported; }
    if (!game::town::PlayerTile(px, py)) { Notify("村の屋外で使ってください", true); return menu::Result::NotReady; }
    if (!world::UnitCursor::Acquire(&owner_token)) { Notify("グリッドカーソルを先に止めてください", true); return menu::Result::Busy; }
    int ax0, ay0, ax1, ay1;
    bounds = items::Acres(ax0, ay0, ax1, ay1) ? rules::BoundsFromAcres(ax0, ay0, ax1, ay1) : rules::Bounds{};
    vx = int(px) - View / 2; vy = int(py) - View / 2;
    MoveView(0, 0);
    if (!game::field_camera::Acquire(&owner_token, CameraTarget, false)) {
        world::UnitCursor::Release(&owner_token);
        Notify("カメラはほかの画面が使っています", true);
        return menu::Result::Busy;
    }
    game::items::SharedNames().Request();
    // 村にある建物の形を先に読み始める（読み終えるたびにコマを集め直す）。
    game::town::Slot slots[game::town::Slots];
    if (game::town::ReadSlots(slots))
        for (const auto &s : slots) if (game::town::rules::IsBuilding(s.id)) game::shapes::Preload(s.id);
    shapes_seen = game::shapes::Revision() - 1;
    mode = Mode::Place;
    no_item_told = false;
    touch.Reset();
    repeat.Reset();
    tick_at = ui::input::NowMs();
    label_id = -2;
    UpdateLabel();
    CollectChips();
    Board().SetModeInput(unsigned(mode), false, 0, 0);
    Board().SetFrame(false, 0, 0, 0, 0, false);
    Panel().Open();
    running = true;
    marks_vx = marks_vy = -1;
    mark_failure_told = 0;
    PublishCursor();
    PublishMarks();
    return menu::Result::Ok;
}

bool Wire() {
    if (wired) return true;
    wired = core::input_block::Global().Acquire("map editor", input_owner) == core::input_block::Result::Ok;
    return wired;
}
void Shutdown() {
    if (running) StopVisuals();
    if (wired) core::input_block::Global().Release(input_owner);
    wired = false;
}

menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    const auto r = Start();
    if (r != menu::Result::Ok) return r;
    // 開いた時に押していたボタンとタッチは、離すまで使わない。
    gate.Filter(ui::input::Read(), true);
    previous = 0;
    core::input_block::Global().Set(input_owner, {core::input_block::group::Everything, 0}); // プレイヤーとゲームの入力を止める
    return menu::Result::Ok;
}
void Close() {
    if (running) StopVisuals();
    core::input_block::Global().Set(input_owner, {0, 0});
}

bool StepOpen() {
    // メニューを開いている間はボタンを 0、タッチは離した扱い。
    const auto pad = gate.Filter(ui::input::Read(), ui::native_panels::PanelInput().Blocked());
    const std::uint16_t pressed = pad.buttons & ~previous;
    previous = pad.buttons;
    FlushNotice();
    if (pressed & button::B) return false;
    if (!running) return false;
    if (const auto why = game::field_camera::LostReason(); why != game::field_camera::Lost::None) {
        StopVisuals();
        Notify(why == game::field_camera::Lost::LeftVillage ? "村の屋外を離れたので止めました"
               : why == game::field_camera::Lost::Foreign  ? "カメラの関数がほかの改造で書き換わっています"
                                                          : "カメラが取れません", true);
        return false;
    }
    if (const char *why = Board().Failure(); *why) { StopVisuals(); Notify(why, true); return false; }
    // 盤面はスライドパッドだけで動かす（押し続けは公共事業エディターと同じ）。
    {
        const std::uint32_t now = ui::input::NowMs();
        unsigned ticks = (now - tick_at) / TickMs;
        if (ticks > MaxTicks) { ticks = MaxTicks; tick_at = now; }
        else tick_at += ticks * TickMs;
        for (unsigned i = 0; i < ticks; ++i) {
            const std::uint32_t fire = repeat.Step(pad.pad);
            int dx = 0, dy = 0;
            if (fire & ui::CursorRepeat::Up) dy -= 1;
            if (fire & ui::CursorRepeat::Down) dy += 1;
            if (fire & ui::CursorRepeat::Left) dx -= 1;
            if (fire & ui::CursorRepeat::Right) dx += 1;
            if (dx || dy) MoveView(dx, dy);
        }
    }
    // 範囲の一覧が出ている間: 十字・A・B は一覧へ渡し、ゲームのタッチは止めない（一覧はゲームのタッチで動く）。
    // L/R・十字上下のモード・A・Y は使わない。スライドパッドは盤面を動かす（上）。
    const bool list = Board().ListBusy();
    Board().SetListKeys(list ? game::MapBoard::ListKeys{(pad.buttons & button::A) != 0, (pad.buttons & button::B) != 0,
                                                       (pad.buttons & button::Up) != 0, (pad.buttons & button::Down) != 0,
                                                       (pad.buttons & button::Left) != 0, (pad.buttons & button::Right) != 0}
                             : game::MapBoard::ListKeys{});
    {
        const core::input_block::Mask block = list ? core::input_block::group::Everything & ~core::input_block::part::Touch
                                                   : core::input_block::group::Everything;
        core::input_block::Global().Set(input_owner, {block, 0});
    }
    // L / R: 実行範囲（スポイトは 1×1 のまま変えない）。
    if (!list && mode != Mode::Pick && (pressed & (button::L | button::R))) {
        const int next = rules::StepRange(side, (pressed & button::R) != 0);
        if (next != side) {
            side = next;
            char text[32];
            std::snprintf(text, sizeof(text), "実行の広さ %dx%d", next, next);
            Notify(text);
        }
    }
    // モード: モード一覧で決まった行（通知なし）→ 十字上下で巡回（通知なし）。
    if (const int decided = Board().TakeModeDecision(); decided >= 0 && decided < int(Mode::Count)) mode = Mode(decided);
    if (!list && (pressed & (button::Up | button::Down))) mode = rules::Cycle(mode, (pressed & button::Down) != 0);
    // 範囲選択を離れたら、音を出さずに一覧を閉じ、運ぶのをやめ、選択を解く。
    if (mode != Mode::Select) touch.LeaveSelect(world);
    // 一覧で決まった行（取消・窓の外のタッチは来ない）。
    if (const int row = Board().TakeListDecision(); row >= 0 && mode == Mode::Select) touch.RunListAction(row, vx, vy, world);
    // タッチ（毎フレーム 1 点）。盤面の出入りの途中は押していない扱い。一覧が出ている間は Touch が点を使わない。
    {
        Touch::Input in;
        in.mode = mode; in.vx = vx; in.vy = vy;
        in.down = pad.touching; in.px = pad.x; in.py = pad.y;
        in.busy = !Board().Live() || Board().Moving() || !Board().Origin(in.origin.x, in.origin.y);
        in.list = Board().ModeListContains(pad.x, pad.y);
        touch.Step(in, world);
    }
    if (!list && (pressed & button::Y)) world.Pick(vx + View / 2, vy + View / 2); // 真ん中のマス（すぐ）
    touch.Center(mode, vx, vy, side, !list && (pressed & button::A) != 0, !list && (pad.buttons & button::A) != 0, world);
    // 下画面へ: コマ・モード一覧の指・範囲の枠・左上の箱。
    CollectChips();
    {
        int x, y;
        const bool held = touch.ListHeld(x, y);
        Board().SetModeInput(unsigned(mode), held, x, y);
        UpdateFrame();
    }
    UpdateLabel();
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
    if (StepOpen()) return true;
    Close();
    return false;
}

const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::ItemsMapEditor, menu::Mode{.open = Open, .step = Step, .close = Close}),
};
const core::Feature feature{"map_editor", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace

const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::map_editor
