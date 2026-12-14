#include "features/map_editor/map_editor.hpp"
#include "core/input_block.hpp"
#include "features/map_editor/rules.hpp"
#include "game/field_camera.hpp"
#include "game/field_items.hpp"
#include "game/generated/api.hpp"
#include "game/item_names.hpp"
#include "game/town_buildings.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/cursor_repeat.hpp"
#include "ui/input/buttons.hpp"
#include "game/building_shapes.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "world/unit_cursor.hpp"
#include <cmath>
#include <cstdio>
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
// 建物のコマ（建物表の各建物の衝突判定のマス）。形を読み終えるたびに集め直す。
constexpr unsigned MaxBuildingCells = 512;
items::Cell building_cells[MaxBuildingCells];
unsigned building_count = 0, shapes_seen = 0;
std::vector<game::MapBoard::Want> wants;
ui::MapPanel &Panel() { return ui::native_panels::Map(); }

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
// 配置するアイテム（メニューの「ドロップアイテム」と同じ値）。0x7FFF を越える値は未設定。
bool PlaceItem(std::uint16_t &id) {
    menu::s32 value = 0;
    if (!menu::ReadSetting(DropItem, value) || value < 0 || value > 0x7FFF) return false;
    id = std::uint16_t(value);
    return true;
}
void NameOf(std::uint16_t id, char *out, std::size_t capacity) {
    if (!game::items::SharedNames().NameUtf8(id, out, capacity)) out[0] = '\0';
}

// スポイト: そのマスの物を配置するアイテムにして、配置モードへ。
bool PickAt(int x, int y) {
    std::uint32_t value;
    if (!items::Read(x, y, value) || rules::IsEmpty(value)) return false;
    const auto id = rules::PickValue(value);
    menu::WriteSetting(DropItem, id);
    mode = Mode::Place;
    char name[64], text[96];
    NameOf(id, name, sizeof(name));
    std::snprintf(text, sizeof(text), "配置するアイテム: %04X %s", unsigned(id), name);
    Notify(text);
    return true;
}
// 配置: 空きのマスにだけ置く。
void PlaceAt(int x, int y) {
    std::uint32_t value;
    if (!items::Read(x, y, value) || !rules::IsEmpty(value)) return;
    std::uint16_t id;
    if (!PlaceItem(id)) {
        if (!no_item_told) { no_item_told = true; Notify("配置するアイテムをメニューかスポイトで選んでください", true); }
        return;
    }
    items::Place(x, y, id);
}
void EraseAt(int x, int y) { items::Erase(x, y); }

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
rules::View3D Current() {
    rules::View3D v;
    v.mode = mode; v.vx = vx; v.vy = vy;
    v.center = true; v.side = rules::RangeSide(side, mode);
    return v;
}
void PublishCursor() {
    rules::CursorCell cells[rules::MaxCursor];
    const unsigned n = rules::CursorCells(Current(), cells, rules::MaxCursor);
    std::vector<world::UnitCursor::Position> positions(n);
    for (unsigned i = 0; i < n; ++i)
        positions[i] = {float(32 * cells[i].cell.x + 16), std::nanf(""), float(32 * cells[i].cell.y + 16)};
    // マイデザインより上・ほかの村の物体より下。
    world::UnitCursor::Desired(&owner_token, true, positions, CursorColour(), true);
}

// A: 真ん中の実行範囲にモードの操作。
void Execute() {
    const auto r = rules::CenterRange(vx, vy, rules::RangeSide(side, mode));
    switch (mode) {
    case Mode::Place:
        no_item_told = false;
        for (int y = r.y0; y <= r.y1; ++y) for (int x = r.x0; x <= r.x1; ++x) PlaceAt(x, y);
        return;
    case Mode::Erase:
        for (int y = r.y0; y <= r.y1; ++y) for (int x = r.x0; x <= r.x1; ++x) EraseAt(x, y);
        return;
    case Mode::Pick:
        PickAt(r.x0, r.y0);
        return;
    default:
        return;
    }
}

// 盤面に出すコマ: 建物（衝突判定のマスごと）→ アイテム（建物の上に載っていても出す）。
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
    for (int j = 0; j < View; ++j)
        for (int i = 0; i < View; ++i) {
            std::uint32_t value;
            if (!items::Read(vx + i, vy + j, value) || rules::IsEmpty(value)) continue;
            const unsigned category = items::Category(value);
            const auto kind = rules::Classify(value, category, items::IsFlower(category));
            wants.push_back({vx + i, vy + j, std::uint8_t(kind), game::MapBoard::Plain});
        }
    Panel().Board().SetChips(wants, vx, vy);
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
    Panel().Close(); // 退場のアニメの後に片付けて下画面を返す
    running = false;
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
    Panel().Open();
    mode = Mode::Place;
    no_item_told = false;
    repeat.Reset();
    tick_at = ui::input::NowMs();
    running = true;
    PublishCursor();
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
    if (const char *why = Panel().Board().Failure(); *why) { StopVisuals(); Notify(why, true); return false; }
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
    // L / R: 実行範囲（スポイトは 1×1 のまま変えない）。
    if (mode != Mode::Pick && (pressed & (button::L | button::R))) {
        const int next = rules::StepRange(side, (pressed & button::R) != 0);
        if (next != side) {
            side = next;
            char text[32];
            std::snprintf(text, sizeof(text), "実行範囲 %dx%d", next, next);
            Notify(text);
        }
    }
    if (pressed & button::A) Execute();
    // 十字上下: モードを巡回（通知は出さない）。
    if (pressed & (button::Up | button::Down)) mode = rules::Cycle(mode, (pressed & button::Down) != 0);
    if (pressed & button::Y) PickAt(vx + View / 2, vy + View / 2);
    CollectChips();
    PublishCursor();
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
