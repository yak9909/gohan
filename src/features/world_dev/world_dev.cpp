#include "features/world_dev/world_dev.hpp"
#ifdef GOHAN_DEV
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "features/world_dev/model_list.hpp"
#include "game/clock.hpp"
#include "game/grass.hpp"
#include "game/hook_batch.hpp"
#include "game/player.hpp"
#include "game/villager_control.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "ui/timed_repeat.hpp"
#include "world/model_viewer.hpp"
#include "world/unit_cursor.hpp"
#include <cmath>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace gohan::features::world_dev {
namespace {
using menu::Result;
using menu::s32;
namespace block = core::input_block;
namespace button = ui::input::button;
using Cursor = world::UnitCursor;
using Viewer = world::ModelViewer::Model;

// 地面のカーソル。
int cursor_owner;
bool cursor_on = false, move_on = false, snap = true, diagonal = false;
int columns = 1, rows = 1, interval = 32, scale = 100;
unsigned colour = 0;
Cursor::Position origin; // 左上のマス
ui::TimedRepeat repeat;
ui::native_panels::InputGate gate;
block::Owner input_owner;

bool Declare() {
    // 色の形式は下位バイトから赤・緑・青。
    constexpr std::uint32_t colours[] = {16711680, 255, 16777215};
    std::vector<Cursor::Position> positions;
    // 村のカメラでは、+X が画面の下、-Z が右。高さは地面。
    for (int row = 0; row < rows; ++row) for (int column = 0; column < columns; ++column)
        positions.push_back({origin[0] + float(row * interval), std::nanf(""),
                             origin[2] - float(column * interval)});
    Cursor::Shape(&cursor_owner, float(scale) / 100, diagonal);
    return Cursor::Desired(&cursor_owner, true, positions, {colours[colour], 128});
}
Result ShowCursor(bool on) {
    if (!on) {
        if (cursor_on) Cursor::Release(&cursor_owner);
        cursor_on = false;
        return Result::Ok;
    }
    if (cursor_on) return Result::Ok;
    if (!game::player::Position(origin)) return Result::NotReady;
    if (!Cursor::Acquire(&cursor_owner)) return Result::Busy;
    if (snap) for (const unsigned axis : {0u, 2u}) origin[axis] = std::floor(origin[axis] / 32) * 32 + 16; // マスの中心
    cursor_on = Declare();
    if (!cursor_on) Cursor::Release(&cursor_owner);
    return cursor_on ? Result::Ok : Result::Failed;
}
bool CursorShown() { return cursor_on; }
void Refresh() { if (cursor_on) Declare(); }
Result NextColour() { colour = (colour + 1) % 3; Refresh(); return Result::Ok; }
Result CursorStatus() {
    const auto s = Cursor::Status();
    menu::PostText("カーソルの状態", ("段 " + std::to_string(s.stage) + "・失敗 " + std::to_string(s.failure) + "・位置 " +
        std::to_string(s.positions) + "・描画 " + std::to_string(s.drawn) + "・ヒープ " +
        std::to_string(s.parent_bytes / 1024) + "KB").c_str());
    return Result::Ok;
}
void StepMove() {
    const bool active = cursor_on && move_on;
    block::Global().Set(input_owner, {active ? block::group::DPad : 0, 0});
    // 一覧やほかの画面が十字を使っている間は、カーソルを動かさない。
    block::Mask others = 0;
    block::Global().ReadOthers(input_owner, others);
    gate.Block(!active || ui::native_panels::PanelInput().Blocked() || ui::native_panels::Catalog().InUse() || (others & block::group::DPad));
    const auto pad = gate.Filter(ui::input::Read());
    const std::uint16_t held = gate.Blocked() ? 0 : pad.buttons & (button::Up | button::Down | button::Left | button::Right);
    if (!repeat.Step(held, ui::input::NowMs())) return;
    origin[0] += float(interval * (bool(held & button::Down) - bool(held & button::Up)));
    origin[2] -= float(interval * (bool(held & button::Right) - bool(held & button::Left)));
    Declare();
}

// 草の濃さ。塗る所は、出しているカーソルのマス。出していなければ足元の 1 マス。
constexpr const char *GrassTitle = "しばふの濃さ";
unsigned grass_value = 255;
Result GrassCells(std::vector<game::grass::Cell> &cells) {
    Cursor::Position at = origin;
    if (!cursor_on && !game::player::Position(at)) return Result::NotReady;
    for (int row = 0; row < (cursor_on ? rows : 1); ++row) for (int column = 0; column < (cursor_on ? columns : 1); ++column) {
        const Cursor::Position world{at[0] + float(row * interval), at[1], at[2] - float(column * interval)};
        if (game::grass::Cell cell; game::grass::CellAt(world.data(), cell)) cells.push_back(cell);
    }
    return cells.empty() ? Result::NotReady : Result::Ok;
}
Result GrassDone(game::Result result, const game::grass::Painted &painted) {
    if (result == game::Result::NotReady) { menu::PostText(GrassTitle, "ここにはしばふの表がありません", true); return Result::Told; }
    if (result != game::Result::Ok) return result == game::Result::Unsupported ? Result::Unsupported : Result::Failed;
    if (!painted.cells) { menu::PostText(GrassTitle, "しばふの生えない地面です", true); return Result::Told; }
    menu::PostText(GrassTitle, (std::to_string(painted.cells) + (painted.shown ? "マスを変えました" : "マスを変えました。見た目は、部屋を移ると変わります")).c_str());
    return Result::Ok;
}
Result PaintGrass() {
    std::vector<game::grass::Cell> cells;
    if (const auto result = GrassCells(cells); result != Result::Ok) return result;
    game::grass::Painted painted;
    const auto result = game::grass::Paint(cells, grass_value, painted);
    return GrassDone(result, painted);
}
Result PaintAllGrass() {
    game::grass::Painted painted;
    const auto result = game::grass::PaintAll(grass_value, painted);
    return GrassDone(result, painted);
}
Result UndoGrass() {
    const auto result = game::grass::Undo();
    if (result == game::Result::NotReady) { menu::PostText(GrassTitle, "戻せる物がありません", true); return Result::Told; }
    return result == game::Result::Ok ? Result::Ok : Result::Unsupported;
}
Result ReadGrass() {
    std::vector<game::grass::Cell> cells;
    if (const auto result = GrassCells(cells); result != Result::Ok) return result;
    unsigned value = 0, most = 0;
    if (!game::grass::Read(cells.front(), value, most)) return Result::NotReady;
    menu::PostText(GrassTitle, ("濃さ " + std::to_string(value) + "（この地面は " + std::to_string(most) + " まで）").c_str());
    return Result::Ok;
}

// モデルの表示。
constexpr const char *ListTitle = "モデルの一覧";
std::unique_ptr<ModelList> models;
bool building = false, picking = false;
unsigned first = 0, picking_first = 0;
std::uint32_t picking_list = 0; // 自分が出した一覧の番号
Viewer model;
world::ModelViewer::Pose pose;

struct Job { std::unique_ptr<ModelList> list; game::romfs::Failure failure{}; bool ok = false; };
void Built(void *context) {
    std::unique_ptr<Job> job(static_cast<Job *>(context));
    building = false;
    if (!job->ok) {
        menu::PostText(ListTitle, ("作れません（" + std::to_string(unsigned(job->failure)) + "）").c_str(), true);
        return;
    }
    models = std::move(job->list);
    menu::PostText(ListTitle, (std::to_string(models->Count()) + " 件（基本 " + std::to_string(models->Base()) + "・更新 " +
                               std::to_string(models->Count() - models->Base()) + "）").c_str());
}
Result BuildList() {
    if (building) return Result::Busy;
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job);
    if (!job) return Result::Failed;
    job->list.reset(new (std::nothrow) ModelList);
    if (!job->list) return Result::Failed;
    building = core::jobs::Submit({job.get(), [](void *p) { auto &j = *static_cast<Job *>(p); j.ok = j.list->Build(j.failure); },
                                   Built, [](void *p) { delete static_cast<Job *>(p); }});
    if (!building) return Result::Busy;
    job.release();
    return Result::Ok;
}
Result Pick() {
    if (picking && ui::native_panels::Catalog().Generation() != picking_list) picking = false; // ほかの機能が差し替えた
    if (picking) { ui::native_panels::Catalog().Close(); picking = false; return Result::Ok; }
    if (!models) { menu::PostText(ListTitle, "先に一覧を作ってください", true); return Result::NotReady; }
    if (ui::native_panels::Catalog().InUse()) return Result::Busy; // ほかの機能の一覧を差し替えない
    std::vector<ui::lists::Row> lines;
    for (unsigned i = first; i < models->Count() && lines.size() < core::limits::CatalogRows; ++i) lines.push_back({.text = models->Path(i), .prefix = {}, .extra = {}});
    if (lines.empty()) { menu::PostText(ListTitle, "この位置にはありません", true); return Result::Failed; }
    if (!ui::native_panels::Catalog().Show(std::move(lines), {}, false)) return Result::Busy;
    picking = true;
    picking_list = ui::native_panels::Catalog().Generation();
    picking_first = first;
    return Result::Ok;
}
void StepPick() {
    // 一覧はほかの機能も使う。自分が出している間だけ決定を取る。
    if (picking && ui::native_panels::Catalog().Generation() != picking_list) picking = false;
    if (!picking) return;
    const int row = ui::native_panels::Catalog().TakeDecision();
    if (row < 0) {
        if (!ui::native_panels::Catalog().InUse()) picking = false;
        return;
    }
    const auto index = picking_first + unsigned(row);
    if (index >= models->Count()) return;
    model.path = models->Path(index);
    model.bytes = models->Bytes(index);
    // 別のファイルにしたら先頭のモデルから（メニューの値も戻す）。
    model.index = 0;
    menu::WriteSetting(static_cast<menu::u16>(menu::MenuId::DevModelIndex), 0);
    menu::PostText("モデル", (model.path + "（" + std::to_string(model.bytes / 1024) + "KB）").c_str());
    if (world::ModelViewer::Shown()) world::ModelViewer::Show(model);
}
Result ShowModel(bool on) {
    if (!on) { world::ModelViewer::Hide(); return Result::Ok; }
    if (model.path.empty()) { menu::PostText("モデル", "先にモデルを選んでください", true); return Result::NotReady; }
    world::ModelViewer::SetPose(pose);
    world::ModelViewer::Show(model);
    return world::ModelViewer::Shown() ? Result::Ok : Result::Failed;
}
const char *WhyModelLost() { return world::ModelViewer::WhyLost() == world::ModelViewer::Lost::Room ? "部屋を移ったので" : "モデルを出せないので"; }
// 固定の間の出し直し。出せなかった部屋では、くり返し試さない。
Result ResumeModel() {
    static std::uint32_t tried = 0;
    const auto room = game::clock::Room();
    if (model.path.empty() || (world::ModelViewer::WhyLost() == world::ModelViewer::Lost::Failed && tried == room)) return Result::NotReady;
    tried = room;
    return ShowModel(true);
}
Result ModelStatus() {
    constexpr const char *stages[] = {"なし", "領域の確保", "読み込み中", "準備", "モデルを探す", "組み立て", "表示中", "失敗"};
    constexpr const char *failures[] = {"", "・指定の誤り", "・メモリ不足", "・領域を作れない", "・準備できない", "・モデルが無い", "・組み立てられない"};
    const auto s = world::ModelViewer::Get();
    std::string text = s.stage < std::size(stages) ? stages[s.stage] : "?";
    if (s.failure < std::size(failures)) text += failures[s.failure];
    if (s.models) text += "・" + s.name + "（全 " + std::to_string(s.models) + "）";
    menu::PostText("モデルの状態", text.c_str(), s.failure != 0);
    return Result::Ok;
}
void SetIndex(s32 value) {
    model.index = unsigned(value);
    if (world::ModelViewer::Shown()) world::ModelViewer::Show(model);
}
template <unsigned Axis> void SetOffset(s32 value) { pose.offset[Axis] = float(value); world::ModelViewer::SetPose(pose); }

// 住民の動き。
constexpr const char *VillagerTitle = "住民を動かす";
constexpr const char *NoVillager = "近くに預かれる住民がいません";
// 住民がいるのに動かせない理由が通信の相手にある時は、そう伝える。
const char *Reason(const char *other) {
    return game::villager::OtherSideLeads() ? "今は相手側が動かしています（相手が建物に入ると交代）" : other;
}
Result Tell(game::Result result, const char *not_ready) {
    switch (result) {
    case game::Result::Ok: return Result::Ok;
    case game::Result::NotReady: menu::PostText(VillagerTitle, Reason(not_ready), true); return Result::Told;
    case game::Result::Unsupported: return Result::Unsupported;
    default: return Result::Failed;
    }
}
Result HoldVillager(bool on) {
    if (on) return Tell(game::villager::Hold(), NoVillager);
    game::villager::Release();
    return Result::Ok;
}
const char *WhyVillagerLost() { return game::villager::Outside() ? "住民がほかの動きを始めたので" : "外を離れたので"; }
// 固定の間の止め直し。会話や行事が済んで、普段の動きに戻った住民を待つ。
Result ResumeVillager() {
    static unsigned wait = 0;
    constexpr unsigned Every = 15;
    if (++wait % Every || !game::villager::Outside()) return Result::NotReady;
    return game::villager::Hold() == game::Result::Ok ? Result::Ok : Result::NotReady;
}
Result WalkVillager() {
    Cursor::Position target = origin;
    if (!cursor_on && !game::player::Position(target)) return Result::NotReady;
    return Tell(game::villager::WalkTo(target), "先に「住民を止める」をONにしてください");
}
Result ChopTree() { return Tell(game::villager::ChopTree(), NoVillager); }
Result DigNearby() { return Tell(game::villager::DigNearby(), NoVillager); }
Result KeepChopping(bool on) { return Tell(game::villager::KeepChopping(on), NoVillager); }
Result DropForPlayer(bool on) { return Tell(game::villager::DropForPlayer(on), NoVillager); }
// 起動した時の戻しと、固定の間の入れ直し。住民が近くに来るまで、知らせずに待つ。
template <game::Result (*Start)(bool)> Result ResumeWork() {
    static unsigned wait = 0;
    constexpr unsigned Every = 15;
    if (++wait % Every || !game::villager::Outside()) return Result::NotReady;
    return Start(true) == game::Result::Ok ? Result::Ok : Result::NotReady;
}
void Count(unsigned count, const char *text) { menu::PostText(VillagerTitle, (std::to_string(count) + text).c_str()); }
Result Move(game::Result (*move)(unsigned &), const char *done, const char *nobody) {
    unsigned count = 0;
    const auto result = Tell(move(count), "今は使えません");
    if (result != Result::Ok) return result;
    if (!count) { menu::PostText(VillagerTitle, Reason(nobody), true); return Result::Told; }
    Count(count, done);
    return Result::Ok;
}
Result GatherVillagers() { return Move(game::villager::Gather, "人を呼びました", "呼べる住民がいません"); }
Result SendVillagersOut() { return Move(game::villager::SendOut, "人が外へ出ます", "外へ出せる住民がいません"); }
Result SendVillagersHome() { return Move(game::villager::SendHome, "人が家に帰ります", "家に帰せる住民がいません"); }
void StepVillager() {
    using game::villager::Event;
    game::villager::Step();
    for (game::villager::Note note; game::villager::Take(note);) {
        const auto fail = [](const char *text) { menu::PostText(VillagerTitle, text, true); };
        switch (note.event) {
        case Event::None: break;
        case Event::Arrived: Count(note.count, "人が着きました"); break;
        case Event::NoPath: fail("そのマスへの道がありません"); break;
        case Event::Stuck: fail("途中で進めなくなりました"); break;
        case Event::Lost: fail("住民がほかの動きを始めたので、やめました"); break;
        case Event::Felled: Count(note.count, "本の木を切り倒しました"); break;
        case Event::NoTree: fail("近くに切れる木がありません"); break;
        case Event::TreeNoPath: fail("木のとなりまで行けません"); break;
        case Event::ChopFailed: fail("木を切れませんでした"); break;
        case Event::Dug: Count(note.count, "個掘り起こしました"); break;
        case Event::NoTarget: fail("近くに掘り起こせる物がありません"); break;
        case Event::TargetNoPath: fail("掘る物のとなりまで行けません"); break;
        case Event::DigFailed: fail("掘り起こせませんでした"); break;
        case Event::NoPlace: fail("近くに置ける場所がありません"); break;
        case Event::PlansLost: Count(note.count, "個は、置く前に外を離れたので置いていません"); break;
        case Event::NoVillager: fail(Reason("置きに行ける住民がいません")); break;
        }
    }
}

void Step() { StepMove(); StepPick(); StepVillager(); }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevCursorShow, menu::Patch{.set = ShowCursor, .is_active = CursorShown}),
    GOHAN_ITEM(menu::MenuId::DevCursorColumns, menu::SettingValue{.applied = [](s32 v) { columns = v; Refresh(); }}),
    GOHAN_ITEM(menu::MenuId::DevCursorRows, menu::SettingValue{.applied = [](s32 v) { rows = v; Refresh(); }}),
    GOHAN_ITEM(menu::MenuId::DevCursorInterval, menu::SettingValue{.applied = [](s32 v) { interval = v; Refresh(); }}),
    GOHAN_ITEM(menu::MenuId::DevCursorScale, menu::SettingValue{.applied = [](s32 v) { scale = v; Refresh(); }}),
    GOHAN_ITEM(menu::MenuId::DevCursorStripes, menu::SettingValue{.applied = [](s32 v) { diagonal = v != 0; Refresh(); }}),
    GOHAN_ITEM(menu::MenuId::DevCursorSnap, menu::SettingValue{.applied = [](s32 v) { snap = v == 0; }}),
    GOHAN_ITEM(menu::MenuId::DevCursorMove, menu::SettingValue{.applied = [](s32 v) { move_on = v != 0; }}),
    GOHAN_ITEM(menu::MenuId::DevCursorColour, menu::Trigger{.run = NextColour}),
    GOHAN_ITEM(menu::MenuId::DevCursorStatus, menu::Trigger{.run = CursorStatus}),
    GOHAN_ITEM(menu::MenuId::DevGrassValue, menu::SettingValue{.applied = [](s32 v) { grass_value = unsigned(v); }}),
    GOHAN_ITEM(menu::MenuId::DevGrassPaint, menu::Trigger{.run = PaintGrass}),
    GOHAN_ITEM(menu::MenuId::DevGrassAll, menu::Trigger{.run = PaintAllGrass}),
    GOHAN_ITEM(menu::MenuId::DevGrassUndo, menu::Trigger{.run = UndoGrass}),
    GOHAN_ITEM(menu::MenuId::DevGrassRead, menu::Trigger{.run = ReadGrass}),
    GOHAN_ITEM(menu::MenuId::DevVillagerTarget, menu::SettingValue{.applied = [](s32 v) { game::villager::SetTarget(v ? game::villager::Target::All : game::villager::Target::Near); }}),
    GOHAN_ITEM(menu::MenuId::DevVillagerNear, menu::SettingValue{.applied = [](s32 v) { game::villager::SetNearFrom(v ? game::villager::NearFrom::Player : game::villager::NearFrom::Villager); }}),
    GOHAN_ITEM(menu::MenuId::DevVillagerHold, menu::Patch{.set = HoldVillager, .is_active = game::villager::Holding, .why_off = WhyVillagerLost, .resume = ResumeVillager}),
    GOHAN_ITEM(menu::MenuId::DevVillagerWalk, menu::Trigger{.run = WalkVillager}),
    GOHAN_ITEM(menu::MenuId::DevVillagerChop, menu::Trigger{.run = ChopTree}),
    GOHAN_ITEM(menu::MenuId::DevVillagerKeep, menu::Patch{.set = KeepChopping, .is_active = game::villager::KeepingChopping, .resume = ResumeWork<game::villager::KeepChopping>}),
    GOHAN_ITEM(menu::MenuId::DevVillagerDig, menu::Trigger{.run = DigNearby}),
    GOHAN_ITEM(menu::MenuId::DevVillagerDrop, menu::Patch{.set = DropForPlayer, .is_active = game::villager::DroppingForPlayer, .resume = ResumeWork<game::villager::DropForPlayer>}),
    GOHAN_ITEM(menu::MenuId::DevVillagerGather, menu::Trigger{.run = GatherVillagers}),
    GOHAN_ITEM(menu::MenuId::DevVillagerOut, menu::Trigger{.run = SendVillagersOut}),
    GOHAN_ITEM(menu::MenuId::DevVillagerHome, menu::Trigger{.run = SendVillagersHome}),
    GOHAN_ITEM(menu::MenuId::DevModelBuild, menu::Trigger{.run = BuildList}),
    GOHAN_ITEM(menu::MenuId::DevModelFirst, menu::SettingValue{.applied = [](s32 v) { first = unsigned(v); }}),
    GOHAN_ITEM(menu::MenuId::DevModelPick, menu::Trigger{.run = Pick}),
    GOHAN_ITEM(menu::MenuId::DevModelShow, menu::Patch{.set = ShowModel, .is_active = world::ModelViewer::Shown, .why_off = WhyModelLost, .resume = ResumeModel}),
    GOHAN_ITEM(menu::MenuId::DevModelIndex, menu::SettingValue{.applied = SetIndex}),
    GOHAN_ITEM(menu::MenuId::DevModelScale, menu::SettingValue{.applied = [](s32 v) { pose.scale = float(v) / 100; world::ModelViewer::SetPose(pose); }}),
    GOHAN_ITEM(menu::MenuId::DevModelX, menu::SettingValue{.applied = SetOffset<0>}),
    GOHAN_ITEM(menu::MenuId::DevModelY, menu::SettingValue{.applied = SetOffset<1>}),
    GOHAN_ITEM(menu::MenuId::DevModelZ, menu::SettingValue{.applied = SetOffset<2>}),
    GOHAN_ITEM(menu::MenuId::DevModelStatus, menu::Trigger{.run = ModelStatus}),
};
bool Wire() {
    if (block::Global().Acquire("world_dev", input_owner) != block::Result::Ok) return false;
    const auto r = core::frame::Global().Add(Step, 45).result;
    if (r == core::frame::Result::Queued || r == core::frame::Result::Unchanged) {
        game::villager::Wire(); // 使えない版では、その項目だけが「対応していない」になる
        game::grass::Wire();
        return true;
    }
    block::Global().Release(input_owner);
    return false;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    block::Global().Release(input_owner);
    ShowCursor(false);
    world::ModelViewer::Hide();
    game::PausedGame pause;
    game::villager::Shutdown();
    game::grass::Shutdown();
}
const core::Feature feature{"world_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::world_dev
#endif
