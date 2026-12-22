#include "features/public_works/works_editor.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "features/public_works/texts.hpp"
#include "game/building_shapes.hpp"
#include "game/field_camera.hpp"
#include "game/generated/api.hpp"
#include "game/town_buildings.hpp"
#include "menu/notice.hpp"
#include "ui/cursor_repeat.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "world/frame_order.hpp"
#include "world/highlight.hpp"
#include "world/preview.hpp"
#include "world/unit_cursor.hpp"
#include <CTRPluginFramework.hpp>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace gohan::features::public_works::editor {
namespace {
namespace town = game::town;
namespace shapes = game::shapes;
namespace hl = game::highlight;
namespace button = ui::input::button;

constexpr int TilesX = 112, TilesY = 96;
constexpr unsigned LabelOwner = 1;
constexpr std::uint8_t CursorTint = 0xB0;
constexpr int HoverTint = 50;              // 移動で何も選んでいない時、合わせた建物に重ねる白の合成度合い
constexpr unsigned LabelFrames = 15;       // 箱の数え直し（約 0.5 秒）
constexpr unsigned RestartFrames = 30;     // 画面遷移の後、再開してよいかを見る間隔
enum class Mode : std::uint8_t { Place, Move, Remove, Count };

int owner_token;
core::input_block::Owner input_owner;
bool wired = false, running = false, waiting = false; // waiting: 画面遷移の後で再開を待つ
Mode mode = Mode::Place;
std::vector<std::uint16_t> kinds;
unsigned kind = 0;
int cx = 0, cy = 0, selected = -1, hover_shown = -1;
unsigned frames = 0, restart_frames = 0;
bool bridge_anchor = false;
unsigned anchor_x = 0, anchor_y = 0;
ui::native_panels::InputGate gate;
std::uint16_t previous = 0;
// スライドパッドの押し続け（向きごと。ui::CursorRepeat）。1 ティックは利用者と合わせた時の長さ（約 16 ms、
// 12 ティック ≒ 200 ms）。エディターの 1 回はゲームの 1 フレーム（村の屋外は約 33 ms）なので、経った時間の分だけ回す。
constexpr std::uint32_t TickMs = 16;
constexpr unsigned MaxTicks = 4; // 1 回で回す上限（長く止まった直後にカーソルが何マスも飛ばないように）
ui::CursorRepeat repeat;
std::uint32_t tick_at = 0;
unsigned shapes_seen = 0;         // 読み終えた形で置き直した時の番号
bool recount = false;             // 操作の直後に箱を数え直す
int preview_noticed = -1;         // プレビューについて知らせた建物

// 通知の受け渡しは 1 枠。満杯で送れなかった失敗の知らせは持ち越して、次のフレームで出し直す。
menu::Notice pending{};
bool has_pending = false;
bool Notify(const char *text) {
    menu::Notice n{};
    std::snprintf(n.title, sizeof(n.title), "%s", "公共事業エディター");
    std::snprintf(n.message, sizeof(n.message), "%s", text);
    n.red = true;
    if (menu::PostNotice(n)) return true;
    if (!has_pending) { pending = n; has_pending = true; }
    return false;
}
void FlushNotice() { if (has_pending && menu::PostNotice(pending)) has_pending = false; }
void Error(const char *text) { Notify(text); }

const shapes::Shape *ShapeOf(std::uint16_t id) { return &shapes::ShapeOf(id); }
bool ReadSlot(int index, town::Slot &out) {
    town::Slot slots[town::Slots];
    if (index < 0 || unsigned(index) >= town::Slots || !town::ReadSlots(slots)) return false;
    out = slots[index];
    return town::rules::IsBuilding(out.id);
}
// カーソルの下の建物。衝突判定の形で引き、無ければゲームの占有マップ（足元の全マス）で引く。
int Hovered() {
    town::Slot slots[town::Slots];
    if (!town::ReadSlots(slots)) return -1;
    const int best = shapes::Hovered(slots, ShapeOf, cx, cy);
    return best >= 0 ? best : town::SlotAtTile(unsigned(cx), unsigned(cy));
}

// カメラの目標 = カーソルのマスの中央。橋を出している時は橋の高さ。
void CameraTarget(float (&out)[3]) {
    out[0] = float(32 * cx + 16);
    out[2] = float(32 * cy + 16);
    if (bridge_anchor) { out[1] = town::CursorHeight(0x90, anchor_x, anchor_y); return; }
    const float pos[3] = {out[0], 0.0f, out[2]};
    out[1] = reinterpret_cast<float (*)(const float *, unsigned)>(game::generated::Field_GetGroundHeightAtWorld_addr)(pos, 0);
}

// 形をカーソルに出す。高さは全部そろえる（橋は村の川の段で一定、ほかは基点の地面）。
void PutShape(std::uint16_t id, int ax, int ay, std::uint32_t colour, std::uint8_t strength) {
    const auto &shape = shapes::ShapeOf(id);
    const int clx = ax < 0 ? 0 : ax >= TilesX ? TilesX - 1 : ax, cly = ay < 0 ? 0 : ay >= TilesY ? TilesY - 1 : ay;
    bridge_anchor = town::IsBridge(id);
    anchor_x = unsigned(clx); anchor_y = unsigned(cly);
    const float height = bridge_anchor ? town::CursorHeight(id, anchor_x, anchor_y) : std::nanf("");
    std::vector<world::UnitCursor::Position> positions;
    for (unsigned i = 0; i < shape.count; ++i) {
        const int x = ax + shape.dx[i], y = ay + shape.dy[i];
        if (x < 0 || y < 0 || x >= TilesX || y >= TilesY) continue;
        // 橋以外は基点の地面（建てた時の高さと同じ）。各マスの地面ではない。
        const float h = bridge_anchor ? height : town::CursorHeight(id, anchor_x, anchor_y);
        positions.push_back({float(32 * x + 16), h, float(32 * y + 16)});
    }
    // マイデザインより上・ほかの村の物体より下（エディターの間だけ描く順を変える）。
    world::UnitCursor::Desired(&owner_token, true, positions, {colour, strength}, true);
}
void PutSingle(std::uint32_t colour, std::uint8_t strength) {
    bridge_anchor = false;
    const world::UnitCursor::Position p{float(32 * cx + 16), std::nanf(""), float(32 * cy + 16)};
    world::UnitCursor::Desired(&owner_token, true, std::span<const world::UnitCursor::Position>(&p, 1), {colour, strength},
        true);
}

// 今のモードで、カーソルの形と設置のプレビューを置き直す。
void UpdateTiles() {
    town::Slot slot;
    switch (mode) {
    case Mode::Place:
        if (kinds.empty()) return;
        PutShape(kinds[kind], cx, cy, hl::Blue, 0); // 色はそのまま
        world::Preview::Show(&owner_token, kinds[kind], unsigned(cx), unsigned(cy));
        return;
    case Mode::Move:
        world::Preview::Hide(&owner_token);
        if (ReadSlot(selected, slot)) { PutShape(slot.id, cx, cy, hl::Blue, CursorTint); return; }
        PutSingle(hl::Blue, CursorTint);
        // 合わせた建物が橋なら、カメラを橋の高さへ。
        if (ReadSlot(Hovered(), slot) && town::IsBridge(slot.id)) { bridge_anchor = true; anchor_x = slot.x; anchor_y = slot.y; }
        return;
    case Mode::Remove:
        world::Preview::Hide(&owner_token);
        if (ReadSlot(selected, slot)) PutShape(slot.id, slot.x, slot.y, hl::Red, CursorTint);
        else PutSingle(hl::Red, CursorTint);
        return;
    default:
        return;
    }
}
// 移動で何も選んでいない時、カーソルを合わせた建物に薄い白を重ねる。
void UpdateHover() {
    if (mode != Mode::Move || selected >= 0) { hover_shown = -1; return; }
    // 動かした建物の置き直しを待つ間は光らせない（表は行き先、実体は元の場所なので、同じ種類の別の建物が光る）。
    if (town::Pending()) { hover_shown = -1; world::Highlight::Clear(); return; }
    const int hovered = Hovered();
    if (hovered == hover_shown) return;
    hover_shown = hovered;
    town::Slot slot;
    if (!ReadSlot(hovered, slot)) { world::Highlight::Clear(); return; }
    world::Highlight::SetStyle(hl::White, HoverTint);
    world::Highlight::Select(slot.id, slot.x, slot.y);
}
void Select(int slot_index) {
    selected = slot_index;
    hover_shown = -1;
    town::Slot slot;
    if (!ReadSlot(slot_index, slot)) world::Highlight::Clear();
    else {
        world::Highlight::SetStyle(mode == Mode::Remove ? hl::Red : hl::Blue, -1);
        world::Highlight::Select(slot.id, slot.x, slot.y);
    }
    UpdateTiles();
    UpdateHover();
}

// 上画面の箱: 設置上限（建物表）・新しい種類の残り・建物用の空きメモリ（余裕を引いた値）。
void UpdateLabels() {
    const auto c = town::ReadCapacity();
    const long reserve_kb = long(town::rules::ParentReserve / 1024);
    char a[48], b[48], m[48];
    if (c.valid) {
        std::snprintf(a, sizeof(a), "設置上限 %u/%u", c.used, c.slots);
        std::snprintf(b, sizeof(b), "新しい種類 あと%u", c.kinds_left);
    } else {
        std::snprintf(a, sizeof(a), "設置上限 -");
        std::snprintf(b, sizeof(b), "新しい種類 -");
    }
    if (c.parent_total) std::snprintf(m, sizeof(m), "%ld/%ldKB", long(c.parent_free / 1024) - reserve_kb, long(c.parent_total / 1024) - reserve_kb);
    else std::snprintf(m, sizeof(m), "-");
    // 上限に届いた・足りない時は赤く。中身が同じ宣言は出し直さない（GameLabel が比べる）。
    ui::native_panels::Labels().Declare(LabelOwner, {{a, 0, c.valid && c.used >= c.slots},
                                                     {b, 0, c.valid && c.kinds_left == 0},
                                                     {m, 0, c.parent_total != 0 && long(c.parent_free / 1024) < reserve_kb}});
}
// 配置モードで、出せないプレビューを知らせる（種類ごとに 1 回）。
void WatchPreview() {
    if (mode != Mode::Place || kinds.empty()) return;
    const auto s = world::Preview::Get();
    if (s.id != int(kinds[kind]) || s.id == preview_noticed) return;
    // 送れなかった時は知らせたことにせず、次のフレームでもう一度（持ち越しの枠は失敗の知らせに使う）。
    if (has_pending) return;
    if (s.unavailable) { if (Notify("この建物にはプレビューがありません")) preview_noticed = s.id; else has_pending = false; }
    else if (s.failed) {
        const bool memory = s.failure == 2 || s.failure == 3; // 空きが足りない・確保できない
        if (Notify(memory ? "メモリの空きが足りないのでプレビューを出しません" : "プレビューを作れませんでした")) preview_noticed = s.id;
        else has_pending = false;
    } else if (s.ready) preview_noticed = s.id;
}

bool ShowList() {
    std::vector<ui::lists::Row> rows;
    for (auto id : kinds) {
        char prefix[8];
        std::snprintf(prefix, sizeof(prefix), "0x%02X", unsigned(id));
        // 名前はゲームの「STR_Fobj_name」があればそれ。無ければモデル名のまま。
        const int message = town::NameMessage(id);
        rows.push_back({town::NameOf(id), message < 0 ? 0u : std::uint32_t(message) + 1, prefix, {}});
    }
    // チャットの上に重ねた一覧（チャットコマンド）が残っている間は出せない。
    if (!ui::native_panels::Catalog().Show(std::move(rows), "STR_Fobj_name", false, false)) return false;
    ui::native_panels::Catalog().Select(int(kind));
    return true;
}

void StopVisuals() {
    game::field_camera::Release(&owner_token);
    world::UnitCursor::Desired(&owner_token, false, {});
    world::UnitCursor::Release(&owner_token);
    world::Preview::Hide(&owner_token);
    world::Preview::StopPrefetch();
    world::Highlight::Clear();
    ui::native_panels::Catalog().Close();
    ui::native_panels::Labels().Declare(LabelOwner, {});
    selected = hover_shown = -1;
    running = false;
}

bool ReadyToStart() {
    unsigned x, y;
    return game::field_camera::Available() && town::PlayerTile(x, y);
}
// quiet: 画面遷移の後の再開。カーソル・モード・種類は前のまま、カメラは最初からカーソルへ置く。
menu::Result Start(bool quiet) {
    unsigned px, py;
    if (!game::field_camera::Available()) { if (!quiet) Error("カメラを動かせません（ほかの改造と重なっていないか）"); return menu::Result::Unsupported; }
    if (!town::PlayerTile(px, py)) { if (!quiet) Error("村の屋外で使ってください"); return menu::Result::NotReady; }
    if (!world::UnitCursor::Acquire(&owner_token)) { Error("グリッドカーソルを先に止めてください"); return menu::Result::Busy; }
    if (!game::field_camera::Acquire(&owner_token, CameraTarget, quiet)) {
        world::UnitCursor::Release(&owner_token);
        Error("カメラはほかの画面が使っています");
        return menu::Result::Busy;
    }
    if (kinds.empty())
        for (std::uint16_t id = 0; id < town::EmptyId; ++id) if (*town::NameOf(id)) kinds.push_back(id);
    // 村にある建物の形を先に読み始める（カーソル操作の途中で待たないように）。
    town::Slot slots[town::Slots];
    if (town::ReadSlots(slots)) for (const auto &s : slots) if (town::rules::IsBuilding(s.id)) shapes::Preload(s.id);
    if (!quiet) { cx = int(px); cy = int(py); mode = Mode::Place; }
    selected = hover_shown = -1;
    repeat.Reset();
    tick_at = ui::input::NowMs();
    shapes_seen = shapes::Revision();
    world::Highlight::Clear();
    running = true;
    UpdateTiles();
    if (!ShowList()) {
        // 一覧はほかの持ち主の物なので閉じない（StopVisuals は使わない）。
        game::field_camera::Release(&owner_token);
        world::UnitCursor::Desired(&owner_token, false, {});
        world::UnitCursor::Release(&owner_token);
        world::Highlight::Clear();
        selected = hover_shown = -1;
        running = false;
        Error("別のリストを使用中です");
        return menu::Result::Busy;
    }
    world::Preview::Prefetch(kinds); // 種類を替えた時に待たないように
    UpdateLabels();
    return menu::Result::Ok;
}

void MoveCursor(int dx, int dy) {
    const int x = std::max(0, std::min(TilesX - 1, cx + dx)), y = std::max(0, std::min(TilesY - 1, cy + dy));
    if (x == cx && y == cy) return;
    cx = x; cy = y;
    if (mode == Mode::Remove) { // 削除は「カーソルの下の建物」がそのまま選択
        const int hovered = Hovered();
        if (hovered != selected) { Select(hovered); return; }
    }
    UpdateTiles();
    UpdateHover();
}

// 閉じた後の、移動の置き直しの決着（読み直しになってもエディターは閉じているので何もしない）。
bool draining = false;
void Drain() {
    FlushNotice();
    if (town::Pending() && !running) { // 開き直したら、開いている側の Step が引き継ぐ

        const auto o = town::Step();
        if (o.pending) return;
        if (o.result != town::Result::Ok) Error(ResultText(o.result));
    }
    core::frame::Global().Remove(Drain);
    draining = false;
}

// 部屋を読み直した後は、見た目を止めて村に戻るのを待ってから再開する。
void AfterChange(const town::Outcome &o) {
    recount = true; // 置いた・消した・動かした直後に箱を数え直す
    if (o.result != town::Result::Ok) { Error(ResultText(o.result)); return; }
    if (o.reloaded) { StopVisuals(); waiting = true; restart_frames = 0; }
}
void Execute() {
    town::Slot slot;
    const int hovered = Hovered();
    switch (mode) {
    case Mode::Place:
        if (!kinds.empty()) AfterChange(town::Place(kinds[kind], unsigned(cx), unsigned(cy)));
        return;
    case Mode::Move: {
        // 選べるのは何も選んでいない時だけ。選んでいる間の A は、ほかの建物の上でも必ず動かす。
        if (selected < 0) {
            if (ReadSlot(hovered, slot)) { cx = slot.x; cy = slot.y; Select(hovered); } // 選んだ建物の基点へカーソルを合わせる
            return;
        }
        const auto o = town::Move(unsigned(selected), unsigned(cx), unsigned(cy));
        Select(-1); // 動かしたら選択を外す
        if (!o.pending) AfterChange(o);
        return;
    }
    case Mode::Remove:
        if (hovered >= 0 && hovered != selected) { Select(hovered); return; }
        if (selected < 0) return;
        {
            const auto o = town::Remove(unsigned(selected));
            if (o.result == town::Result::Ok && !o.reloaded) Select(Hovered());
            AfterChange(o);
        }
        return;
    default:
        return;
    }
}
// 配置: カーソルの下（無ければ一番近く）の建物の種類を、配置する建物にする。
void CopyKind() {
    town::Slot slots[town::Slots];
    int index = Hovered();
    if (index < 0 && town::ReadSlots(slots)) index = town::rules::NearestTo(slots, unsigned(cx), unsigned(cy));
    town::Slot slot;
    if (!ReadSlot(index, slot)) { Error("近くに建物がありません"); return; }
    for (unsigned k = 0; k < kinds.size(); ++k)
        if (kinds[k] == slot.id) {
            kind = k;
            ui::native_panels::Catalog().Select(int(k));
            UpdateTiles();
            return;
        }
    Error("この建物は配置の一覧にありません");
}
} // namespace

bool Wire() {
    if (wired) return true;
    wired = core::input_block::Global().Acquire("works editor", input_owner) == core::input_block::Result::Ok;
    game::field_camera::Wire(); // 失敗してもエディターを開く時に「カメラが取れない」で断る
    return wired;
}
void Shutdown() {
    if (draining) core::frame::Global().Remove(Drain);
    draining = false;
    if (running) StopVisuals();
    if (wired) core::input_block::Global().Release(input_owner);
    game::field_camera::Shutdown();
    wired = false;
}

menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    waiting = false;
    const auto r = Start(false);
    if (r != menu::Result::Ok) return r;
    // 開いた時に押していたボタンは、離すまで使わない。
    gate.Filter(ui::input::Read(), true);
    previous = 0;
    core::input_block::Global().Set(input_owner, {core::input_block::group::Everything, 0}); // プレイヤーを止める
    return menu::Result::Ok;
}

void Close() {
    if (running) StopVisuals();
    waiting = false;
    // 形は閉じても覚えておく（開き直した時に 1 マスから始めない。最大 64 種類）。読めなかった形だけ捨てて次に読み直す。
    shapes::ForgetFailed();
    core::input_block::Global().Set(input_owner, {0, 0});
    // 移動の置き直しを待っている途中なら、閉じた後も決着まで回す（回さないと以後の操作がずっと Busy）。
    if (town::Pending() && !draining) {
        const auto r = core::frame::Global().Add(Drain, world::order::Editor).result;
        draining = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
    }
}

namespace {
bool StepOpen() {
    auto pad = gate.Filter(ui::input::Read(), ui::native_panels::PanelInput().Blocked());
    const std::uint16_t pressed = pad.buttons & ~previous;
    previous = pad.buttons;
    FlushNotice();
    if (pressed & button::B) return false; // 閉じる（再開を待つ間も）
    if (waiting) {
        // 画面遷移の後: 村の屋外に戻ってカメラとプレイヤーが揃ったら再開する。
        if (++restart_frames % RestartFrames == 0 && ReadyToStart() && Start(true) == menu::Result::Ok) waiting = false;
        game::field_camera::Step();
        return true;
    }
    if (!running) return false;
    if (town::Pending()) {
        const auto o = town::Step();
        if (!o.pending) {
            AfterChange(o);
            if (!running) return true; // 読み直しになった: 見た目を止めたこのフレームでは、もう何も作らない
            Select(mode == Mode::Remove ? Hovered() : selected); // 置き直した実体で光とカーソルを取り直す
        }
    }
    if (game::field_camera::LostReason() != game::field_camera::Lost::None) {
        const auto why = game::field_camera::LostReason();
        StopVisuals();
        if (why == game::field_camera::Lost::LeftVillage) { waiting = true; restart_frames = 0; return true; }
        Error(why == game::field_camera::Lost::Foreign ? "カメラの関数がほかの改造で書き換わっています" : "カメラが取れません");
        return false;
    }
    // 形を読み終えたら、読み終えた形で置き直す（読み終わるまでは基点の 1 マス）。
    if (shapes::Revision() != shapes_seen) {
        shapes_seen = shapes::Revision();
        if (mode == Mode::Remove && Hovered() != selected) Select(Hovered());
        else { hover_shown = -1; UpdateTiles(); UpdateHover(); }
    }

    // スライドパッド（CPad の向き。画面の上 = マスの -y）。下画面の一覧が入力を取っている間は 0。
    {
        const std::uint32_t now = ui::input::NowMs();
        unsigned ticks = (now - tick_at) / TickMs;
        if (ticks > MaxTicks) { ticks = MaxTicks; tick_at = now; }
        else tick_at += ticks * TickMs;
        for (unsigned i = 0; i < ticks && running; ++i) {
            const std::uint32_t fire = repeat.Step(pad.pad);
            if (fire & ui::CursorRepeat::Up) MoveCursor(0, -1);
            if (fire & ui::CursorRepeat::Down) MoveCursor(0, +1);
            if (fire & ui::CursorRepeat::Left) MoveCursor(-1, 0);
            if (fire & ui::CursorRepeat::Right) MoveCursor(+1, 0);
        }
    }

    if (pressed & (button::L | button::R)) {
        const unsigned count = unsigned(Mode::Count), now = unsigned(mode);
        mode = Mode((pressed & button::R) ? (now + 1) % count : (now + count - 1) % count);
        // 削除はカーソルの下がそのまま選択。移動と配置は選択なしで始める。
        Select(mode == Mode::Remove ? Hovered() : -1);
    }
    // 配置する種類は下画面の一覧で決める（十字で動かすか、選んである行に触れる）。ほかのモードなら、同じ種類でも配置に切り替える。
    const int chosen = ui::native_panels::Catalog().TakeDecision();
    if (chosen >= 0 && unsigned(chosen) < kinds.size() && (mode != Mode::Place || unsigned(chosen) != kind)) {
        kind = unsigned(chosen);
        if (mode != Mode::Place) { mode = Mode::Place; Select(-1); }
        else UpdateTiles();
    }
    if (pressed & button::A) Execute();
    if (!running) return true; // 実行で読み直しになった
    if ((pressed & button::X) && mode == Mode::Place) CopyKind();
    if (++frames % LabelFrames == 0 || recount) { recount = false; UpdateLabels(); }
    WatchPreview();
    game::field_camera::Step();
    return true;
}
} // namespace

// false を返すと、メニューは画面を閉じた扱いにする（close は呼ばない）ので、ここで片付ける。
bool Step() {
    if (StepOpen()) return true;
    Close();
    return false;
}
} // namespace gohan::features::public_works::editor
