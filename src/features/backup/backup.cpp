#include "features/backup/backup.hpp"
#include "core/crc32.hpp"
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "core/signal.hpp"
#include "core/sync.hpp"
#include "features/backup/store.hpp"
#include "game/backup_native.hpp"
#include "game/bottom_screen.hpp"
#include "game/reaction_exit.hpp"
#include "game/save_archive.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include <cstring>
#include <ctime>
#include <new>

namespace gohan::features::backup {
namespace {
namespace guard = game::save_unlock;
namespace native = game::backup;
namespace panels = ui::native_panels;
namespace block = core::input_block;
using data::Kind;
constexpr unsigned MaxWait = 300, RowChars = 34;
constexpr const char *CheckpointSaves = "/3ds/Checkpoint/saves";

// 画面の流れ。Listing は一覧が出ている間、Closing は一覧が片付くのを待つ間。
enum class Phase { Off, Opening, Listing, Closing, Asking, Working, Writing }; // Writing: ゲームがベストフレンドのファイルを書く間
enum class Pick { Target, File, Resident, From, Loading }; // 今の一覧で選ぶ物
// SD の作業。1 度に 1 つだけ。
enum class Op { None, Scan, Inspect, Load, SaveNew, SaveBefore, Full };

struct Flow {
    Phase phase = Phase::Off;
    Pick pick = Pick::Loading;
    Kind kind = Kind::Photo;
    bool restore = false, answered = false, yes = false, blank = false;
    guard::Owner owner;
    game::reaction_exit::Session book;
    unsigned target = 0, resident = 0, from = 0, waited = 0;
    std::uint32_t generation = 0;
    Entry entry;
    std::vector<Entry> entries;
    std::vector<unsigned> rows; // 行ごとの番号
    data::Bytes payload;
    std::uint32_t before = 0; // 控えた時の値の検査値
} flow;
// 作業のスレッドへ渡す物。running の間、ゲームのスレッドは触らない。
struct Work {
    Op op = Op::None;
    bool running = false, queued = false, orphan = false, ok = false;
    Kind kind = Kind::Photo;
    Entry entry;
    unsigned resident = 0, from = 0;
    std::uint16_t player = 0, town = 0;
    std::string stamp, label, name;
    data::Bytes payload;
    std::vector<Entry> entries;
    struct Choice { unsigned index; std::string name; };
    std::vector<Choice> residents, choices;
    game::save_archive::End end = game::save_archive::End::Ok;
    bool no_checkpoint = false, copying = false;
} work;
bool ready = false;
core::SpinMutex copy_gate; // 全体の写しの途中の物に触る間
core::Signal stop, leaving; // stop: 全体の写しをやめる。leaving: 終了するので、読み込みもやめる
block::Owner input_owner;
std::uint16_t held = 0;

const char *Label(Kind kind) {
    constexpr const char *Names[data::Kinds] = {"ソパカの画像", "夢番地", "ソパカバッジ", "マイデザイン", "マイデザイン", "掲示板", "掲示板", "ベストフレンド"};
    return Names[unsigned(kind)];
}
void Tell(const char *text, bool red = false) { menu::PostText(work.op == Op::Full ? "全てを保存" : Label(flow.kind), text, red); }
std::string Stamp() {
    const auto now = std::time(nullptr);
    const auto *date = now == std::time_t(-1) ? nullptr : std::localtime(&now);
    char text[32] = "backup";
    if (date) std::strftime(text, sizeof(text), "%Y-%m-%d %Hh%Mm%S", date);
    return text;
}
Roots FindRoots() {
#ifndef __3DS__
    return {testRoot, FindCheckpoint(testRoot + "/saves", game::save_archive::UniqueId())};
#endif
    char own[128] = "";
    core::files::TitlePath(own, sizeof(own), "backup");
    return {own, FindCheckpoint(CheckpointSaves, game::save_archive::UniqueId())};
}

// ---- SD の作業 ----
void Full() {
    core::LockGuard lock(copy_gate);
    auto &w = work;
    using game::save_archive::End;
    const auto roots = FindRoots();
    // 全部そろってから Checkpoint の場所へ移す。途中で止まった物を、使えるバックアップに見せない。
    const auto fresh = roots.own + "/unfinished";
    if (!w.copying) {
        w.no_checkpoint = roots.checkpoint.empty();
        if (w.no_checkpoint) { w.end = End::Open; return; }
        core::files::RemoveFolder(fresh.c_str()); // 前の回が途中で止まった物
        w.end = core::files::MakeFolders(fresh.c_str()) ? game::save_archive::Begin(fresh) : End::Write;
        w.copying = w.end == End::Busy;
    } else w.end = game::save_archive::Step(stop);
    if (w.end == End::Busy && stop.Get()) w.end = game::save_archive::Step(stop); // 続きの作業は来ないかもしれない。ここで閉じる
    if (w.end == End::Busy) return;
    w.copying = false;
    if (w.end != End::Ok) { core::files::RemoveFolder(fresh.c_str()); return; }
    w.name = "gohan " + w.stamp;
    w.ok = core::files::MoveFolder(fresh.c_str(), (roots.checkpoint + "/" + w.name).c_str());
    if (!w.ok) { w.end = End::Write; core::files::RemoveFolder(fresh.c_str()); }
}
void Inspect() {
    auto &w = work;
    FileSource source(FindRoots(), w.entry);
    w.residents.clear();
    for (unsigned i = 0; i < data::Residents; ++i)
        if (std::string name; data::ResidentName(source, i, name)) w.residents.push_back({i, name});
    w.ok = !w.residents.empty();
}
void Load() {
    auto &w = work;
    const auto roots = FindRoots();
    w.choices.clear();
    if (!w.entry.checkpoint) { w.ok = backup::Load(roots, w.kind, w.entry, w.payload); return; }
    if (w.kind == Kind::Friend) { w.ok = LoadFriends(roots, w.entry, w.player, w.town, w.payload); return; }
    FileSource source(roots, w.entry);
    // 1 枚・1 件を選ぶ前は、選べる物の名前を集める。from が決まっていれば中身を読む。
    const unsigned count = data::Info(w.kind).choices;
    if (count > 1 && w.from >= count) {
        for (unsigned i = 0; i < count; ++i)
            if (std::string name; data::ChoiceName(source, w.kind, w.resident, i, name)) w.choices.push_back({i, name});
        w.ok = !w.choices.empty();
    } else w.ok = data::Extract(source, w.kind, w.resident, count > 1 ? w.from : 0, w.payload);
}
void RunWork(void *) {
    auto &w = work;
    w.ok = false;
    switch (w.op) {
    case Op::None: return;
    case Op::Scan: w.entries = Scan(FindRoots(), w.kind, leaving); w.ok = true; return;
    case Op::Inspect: return Inspect();
    case Op::Load: return Load();
    case Op::SaveNew:
    case Op::SaveBefore: w.ok = Save(FindRoots(), w.kind, w.stamp, w.label, std::move(w.payload), w.op == Op::SaveBefore); return;
    case Op::Full: return Full();
    }
}
void Finished(void *);
void Dropped(void *) { work.running = work.queued = false; }
void Queue(Op op) { work.op = op; work.queued = true; work.orphan = false; }
void StepQueue() {
    if (work.queued && !work.running && core::jobs::Submit({nullptr, RunWork, Finished, Dropped})) {
        work.queued = false;
        work.running = true;
    }
}

// ---- 流れ ----
void Answer(bool yes) { flow.answered = true; flow.yes = yes; }
void Finish() {
    if (flow.generation && panels::Catalog().Generation() == flow.generation) panels::Catalog().Close();
    menu::CancelAskFor(Answer);
    if (work.queued && work.op != Op::Full) work.queued = false;
    if (work.running && work.op != Op::Full) work.orphan = true; // 終わっても、次へ進めない
    flow = {};
}
void Failed(const char *why) { Tell(why, true); Finish(); }
bool Free() {
    const auto lease = ui::bottom_screen_lease::Status();
    return !lease.requested && !lease.hidden && !lease.restoring && lease.restored && lease.drained && !lease.stopping &&
           !panels::Choices().InUse() && !panels::Catalog().InUse();
}
std::string Short(const std::string &text) { // 一覧の字数に収める。UTF-8 の字の途中では切らない
    unsigned chars = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
        if ((text[i] & 0xC0) != 0x80 && ++chars > RowChars) return text.substr(0, i);
    return text;
}
void Show(Pick pick, std::vector<std::string> names, std::vector<unsigned> numbers) {
    std::vector<ui::lists::Row> rows;
    for (const auto &name : names) rows.push_back({Short(name), 0, {}, {}});
    if (!panels::Catalog().Show(std::move(rows), {}, false)) return Failed("一覧を出せませんでした");
    flow.generation = panels::Catalog().Generation();
    flow.rows = std::move(numbers);
    flow.pick = pick;
    flow.phase = Phase::Listing;
    flow.waited = 0;
}
void Wait(Op op) { // 読む間も一覧は出しておく
    work.kind = flow.kind;
    work.entry = flow.entry;
    work.resident = flow.resident;
    work.from = flow.from;
    work.player = flow.owner.playerId;
    work.town = flow.owner.townId;
    Queue(op);
    Show(Pick::Loading, {"読み込み中…"}, {0});
}
void ShowTargets() {
    native::LiveSource live(flow.owner);
    std::vector<std::string> names;
    std::vector<unsigned> numbers;
    for (unsigned i = 0; i < data::Info(flow.kind).choices; ++i) {
        std::string name;
        if (!data::ChoiceName(live, flow.kind, flow.owner.slot, i, name)) {
            if (!flow.restore || !data::Blank(live, flow.kind, flow.owner.slot, i)) continue;
            name = std::to_string(i + 1) + " （空き）";
        }
        names.push_back(std::move(name));
        numbers.push_back(i);
    }
    if (names.empty()) return Failed("選べる物がありません");
    Show(Pick::Target, std::move(names), std::move(numbers));
}
void CloseList() { panels::Catalog().Close(); flow.phase = Phase::Closing; flow.waited = 0; }
// 今の値の検査値。控えた後に変わったかを見る。
bool Current(std::uint32_t &sum) {
    if (flow.kind == Kind::Friend) return native::SumFriends(flow.owner, sum);
    native::LiveSource live(flow.owner);
    data::Bytes now;
    if (!data::Extract(live, flow.kind, flow.owner.slot, flow.target, now)) return false;
    sum = core::Crc32(now);
    return true;
}
// 今の値を、裏で書くために写す。
bool Take(data::Bytes &out) {
    native::LiveSource live(flow.owner);
    return flow.kind == Kind::Friend ? native::ReadFriends(flow.owner, out) : data::Extract(live, flow.kind, flow.owner.slot, flow.target, out);
}
bool Snapshot() {
    native::LiveSource live(flow.owner);
    if (!Take(work.payload)) return false;
    work.kind = flow.kind;
    work.stamp = Stamp();
    work.label = data::FileLabel(live, flow.kind, flow.owner.slot, work.payload);
    return true;
}
void Collect() {
    native::LiveSource live(flow.owner);
    if (data::Blank(live, flow.kind, flow.owner.slot, flow.target)) return Failed(flow.kind == Kind::Photo ? "画像がありません" : "保存する物がありません");
    if (!Snapshot()) return Failed("今のデータを確かめられないため、保存しませんでした");
    flow.phase = Phase::Working;
    Queue(Op::SaveNew);
}
void Begin() {
    if (!flow.restore) return data::Info(flow.kind).choices > 1 ? ShowTargets() : Collect();
    Wait(Op::Scan);
}
void Loaded() { // 中身がそろった。戻す先を選ぶか、確認へ
    flow.payload = std::move(work.payload);
    if (flow.kind == Kind::Friend) { // 使えない物は、控えを作る前に断る
        const auto result = native::CheckFriends(flow.owner, flow.payload);
        if (result == game::Result::Unsupported) return Failed("別のプレイヤーのバックアップです");
        if (result != game::Result::Ok) return Failed("ファイルが壊れているか、形が違います");
    }
    if (data::Info(flow.kind).choices > 1) return ShowTargets();
    CloseList();
}
void Chosen(unsigned number) {
    switch (flow.pick) {
    case Pick::Loading: return;
    case Pick::File:
        flow.entry = flow.entries[number];
        flow.from = data::DesignCount + data::PostCount; // まだ選んでいない
        flow.resident = 0;
        return Wait(flow.entry.checkpoint && data::Info(flow.kind).resident && flow.kind != Kind::Friend ? Op::Inspect : Op::Load);
    case Pick::Resident: flow.resident = number; return Wait(Op::Load);
    case Pick::From: flow.from = number; return Wait(Op::Load);
    case Pick::Target:
        flow.target = number;
        return CloseList();
    }
}
void AfterFull() {
    using game::save_archive::End;
    if (work.ok) return Tell(("Checkpointに保存しました: " + work.name).c_str());
    if (work.no_checkpoint) return Tell("先にCheckpointを1回起動し、このゲームを表示させてください", true);
    switch (work.end) {
    case End::NoSpace: return Tell("SDの空きが足りません", true);
    case End::Interrupted: return Tell("ゲームのセーブが始まったため、やめました", true);
    case End::Open: return Tell("セーブデータを開けませんでした", true);
    case End::Strange: return Tell("セーブデータの形が違うため、保存しませんでした", true);
    case End::Read: return Tell("セーブデータを読めませんでした", true);
    default: return Tell("SDに書けませんでした", true);
    }
}
void Finished(void *) {
    auto &w = work;
    w.running = false;
    if (w.op == Op::Full) {
        if (w.end == game::save_archive::End::Busy) { w.queued = true; return; } // 続き。ほかの作業の後ろに並び直す
        AfterFull();
        w.op = Op::None;
        return;
    }
    if (w.orphan || flow.phase == Phase::Off) return;
    switch (w.op) {
    case Op::None:
    case Op::Full: return;
    case Op::SaveNew:
        if (!w.ok) return Failed("SDに保存できませんでした");
        Tell(("保存しました: " + w.stamp).c_str());
        return Finish();
    case Op::SaveBefore:
        if (!w.ok) return Failed("今の状態を保存できないため、復元をやめました");
        flow.waited = 0;
        flow.answered = true; // 控えができた。Working で書く
        return;
    case Op::Scan: {
        flow.entries = std::move(w.entries);
        if (flow.entries.empty()) return Failed("バックアップがありません");
        std::vector<std::string> names;
        std::vector<unsigned> numbers;
        for (const auto &entry : flow.entries) {
            names.push_back(DisplayName(entry));
            numbers.push_back(unsigned(numbers.size()));
        }
        return Show(Pick::File, std::move(names), std::move(numbers));
    }
    case Op::Inspect:
        if (!w.ok) return Failed("バックアップの中の住人を読めませんでした");
        if (w.residents.size() == 1) { flow.resident = w.residents[0].index; return Wait(Op::Load); }
        break;
    case Op::Load:
        if (!w.ok) return Failed(w.entry.checkpoint ? "このバックアップには、使えるデータがありません" : "ファイルが壊れているか、形が違います");
        if (w.choices.empty()) return Loaded();
        break;
    }
    const auto &list = w.op == Op::Inspect ? w.residents : w.choices;
    std::vector<std::string> names;
    std::vector<unsigned> numbers;
    for (const auto &item : list) { names.push_back(item.name); numbers.push_back(item.index); }
    const auto pick = w.op == Op::Inspect ? Pick::Resident : Pick::From;
    Show(pick, std::move(names), std::move(numbers));
}
void StepOpening() {
    using game::reaction_exit::State;
    if (!Free()) return Failed("別の画面が開いたため中止しました");
    const auto book = game::reaction_exit::Close(flow.book);
    if (book == State::Unsupported) return Failed("リアクション帳を閉じてから使ってください");
    if (book == State::Clear && game::ReadBottomScreen().field_ready) return Begin();
    if (++flow.waited >= MaxWait) Failed("画面が戻らないため中止しました");
}
void StepListing(bool cancel) {
    if (panels::Catalog().Generation() != flow.generation || !panels::Catalog().InUse()) return Failed("別の画面が開いたため中止しました");
    if (cancel) return Finish();
    const int row = panels::Catalog().TakeDecision();
    if (row >= 0 && std::size_t(row) < flow.rows.size()) Chosen(flow.rows[std::size_t(row)]);
}
void StepClosing() {
    if (++flow.waited >= MaxWait) return Failed("画面が戻らないため中止しました");
    if (!Free() || !game::ReadBottomScreen().field_ready) return;
    flow.generation = 0;
    if (!flow.restore) return Collect();
    if (menu::Ask({"選んだバックアップに戻しますか？\n今の状態は、先に自動で保存します。", "復元", Answer})) {
        flow.answered = false;
        flow.phase = Phase::Asking;
    }
}
void StepAsking() {
    if (!flow.answered) return;
    if (!flow.yes) return Finish();
    native::LiveSource live(flow.owner);
    flow.phase = Phase::Working;
    flow.waited = 0;
    flow.blank = flow.answered = data::Blank(live, flow.kind, flow.owner.slot, flow.target); // 空なら、控える物が無い
    if (flow.blank) return;
    if (!Snapshot()) return Failed("今の状態を確かめられないため、復元をやめました");
    if (!Current(flow.before)) return Failed("今の状態を確かめられないため、復元をやめました");
    Queue(Op::SaveBefore);
}
void StepWorking() {
    if (!flow.restore || !flow.answered) return;
    guard::Refusal why = guard::Refusal::None;
    // 待っている間に今の値が変わっていたら、控えに無い物を上書きしない。
    native::LiveSource live(flow.owner);
    std::uint32_t now = 0;
    if (flow.blank ? !data::Blank(live, flow.kind, flow.owner.slot, flow.target) : !Current(now) || now != flow.before)
        return Failed("今のデータが変わったため、復元をやめました");
    const bool friends = flow.kind == Kind::Friend;
    const auto result = friends ? native::StartFriends(flow.owner, flow.payload, why) : native::Restore(flow.owner, flow.kind, flow.target, flow.payload, why);
    if (result == game::Result::NotReady) {
        if (why == guard::Refusal::Menu && ++flow.waited < MaxWait) return; // ほかの画面が閉じるのを待つ
        return Failed(guard::ReasonText(why));
    }
    if (result == game::Result::Unsupported) return Failed("別のプレイヤーのバックアップです");
    if (friends && result != game::Result::Ok) return Failed("中身が壊れているか、今は使えないため、復元をやめました");
    if (friends) { flow.phase = Phase::Writing; return; }
    if (result != game::Result::Ok) return Failed("復元できませんでした。セーブせずに終了してください");
    Tell("復元しました。ゲームでセーブすると残ります");
    Finish();
}
void StepWriting() { // ここから先は、ゲームが書き終わるまでやめない
    const auto state = native::StepFriends();
    if (state == native::Writing::Busy) return;
    if (state == native::Writing::Failed) return Failed("ファイルに書けませんでした。ゲームを再起動してください");
    Tell("復元して、保存しました");
    Finish();
}
void Step() {
    if (!ready) return;
    const auto pad = ui::input::Read();
    const bool blocked = panels::PanelInput().Blocked();
    const auto pressed = std::uint16_t(pad.buttons & ~held);
    held = pad.buttons;
    if (!native::SaveIdle()) stop.Set(); // 全体の写しは、ゲームのセーブと重なったら捨てる
    StepQueue();
    if (flow.phase == Phase::Writing) StepWriting();
    else if (flow.phase != Phase::Off) {
        guard::Refusal why = guard::Refusal::None;
        if (guard::Current(guard::Phase::Capture, &why) != flow.owner) {
            Failed(guard::ReasonText(why == guard::Refusal::None ? guard::Refusal::Person : why));
        } else switch (flow.phase) {
        case Phase::Off:
        case Phase::Writing: break;
        case Phase::Opening: StepOpening(); break;
        case Phase::Listing: StepListing(!blocked && (pressed & ui::input::button::B)); break;
        case Phase::Closing: StepClosing(); break;
        case Phase::Asking: StepAsking(); break;
        case Phase::Working: StepWorking(); break;
        }
    }
    // 一覧の操作で、プレイヤーを動かさない。
    // 終わるまでは、ゲームの画面を開いたり、セーブを始めたりもさせない。
    const bool busy = (flow.phase != Phase::Off && flow.phase != Phase::Opening) || (work.op == Op::Full && (work.running || work.queued));
    block::Global().Set(input_owner, {busy ? block::group::Everything : 0, 0});
}
menu::Result Start(Kind kind, bool restore) {
    if (!ready) return menu::Result::Unsupported;
    if (flow.phase != Phase::Off || work.running || work.queued || !Free()) return menu::Result::Busy;
    guard::Refusal why = guard::Refusal::Unavailable;
    const auto owner = guard::Current(guard::Phase::Capture, &why);
    if (!owner) { menu::PostText(Label(kind), guard::ReasonText(why), true); return menu::Result::Told; }
    // 大きいデータを扱う前に、足りるかを見る。途中で足りなくなると、ゲームごと落ちる。
    if (kind == Kind::Friend) {
        const std::unique_ptr<std::uint8_t[]> room(new (std::nothrow) std::uint8_t[data::FriendBytes * 4]);
        if (!room) { menu::PostText(Label(kind), "メモリが足りません。ほかの機能を閉じてから使ってください", true); return menu::Result::Told; }
    }
    flow = {};
    flow.phase = Phase::Opening;
    flow.kind = kind;
    flow.restore = restore;
    flow.owner = owner;
    return menu::Result::Ok;
}
template <Kind K, bool Restore> menu::Result Run() { return Start(K, Restore); }
menu::Result RunFull() {
    if (!ready) return menu::Result::Unsupported;
    if (flow.phase != Phase::Off || work.running || work.queued) return menu::Result::Busy;
    guard::Refusal why = guard::Refusal::Unavailable;
    if (!guard::Current(guard::Phase::Capture, &why)) { menu::PostText("全てを保存", guard::ReasonText(why), true); return menu::Result::Told; }
    stop.Set(false);
    work.copying = work.ok = false;
    work.stamp = Stamp();
    work.end = game::save_archive::End::Ok;
    Queue(Op::Full);
    Tell("保存しています。終わるまで操作できません");
    return menu::Result::Told;
}
bool Wire() {
    if (block::Global().Acquire("backup", input_owner) != block::Result::Ok) return false;
    leaving.Set(false);
    ready = native::Wire(); // 使えない版では、項目だけが「対応していない」になる
    const auto result = core::frame::Global().Add(Step, 46).result;
    if (result == core::frame::Result::Queued || result == core::frame::Result::Unchanged) return true;
    block::Global().Release(input_owner);
    return ready = false;
}
void Shutdown() {
    StopForExit();
    ready = false;
    core::frame::Global().Remove(Step);
    Finish();
    block::Global().Release(input_owner);
    ReleaseForExit();
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::BackupAll, menu::Trigger{.run = RunFull}),
    GOHAN_ITEM(menu::MenuId::BackupFriendSave, menu::Trigger{.run = Run<Kind::Friend, false>}),
    GOHAN_ITEM(menu::MenuId::BackupFriendLoad, menu::Trigger{.run = Run<Kind::Friend, true>}),
    GOHAN_ITEM(menu::MenuId::BackupPhotoSave, menu::Trigger{.run = Run<Kind::Photo, false>}),
    GOHAN_ITEM(menu::MenuId::BackupPhotoLoad, menu::Trigger{.run = Run<Kind::Photo, true>}),
    GOHAN_ITEM(menu::MenuId::BackupDreamSave, menu::Trigger{.run = Run<Kind::Dream, false>}),
    GOHAN_ITEM(menu::MenuId::BackupDreamLoad, menu::Trigger{.run = Run<Kind::Dream, true>}),
    GOHAN_ITEM(menu::MenuId::BackupBadgeSave, menu::Trigger{.run = Run<Kind::Badge, false>}),
    GOHAN_ITEM(menu::MenuId::BackupBadgeLoad, menu::Trigger{.run = Run<Kind::Badge, true>}),
    GOHAN_ITEM(menu::MenuId::BackupDesignSave, menu::Trigger{.run = Run<Kind::Design, false>}),
    GOHAN_ITEM(menu::MenuId::BackupDesignLoad, menu::Trigger{.run = Run<Kind::Design, true>}),
    GOHAN_ITEM(menu::MenuId::BackupDesignSaveAll, menu::Trigger{.run = Run<Kind::Designs, false>}),
    GOHAN_ITEM(menu::MenuId::BackupDesignLoadAll, menu::Trigger{.run = Run<Kind::Designs, true>}),
    GOHAN_ITEM(menu::MenuId::BackupBoardSave, menu::Trigger{.run = Run<Kind::Post, false>}),
    GOHAN_ITEM(menu::MenuId::BackupBoardLoad, menu::Trigger{.run = Run<Kind::Post, true>}),
    GOHAN_ITEM(menu::MenuId::BackupBoardSaveAll, menu::Trigger{.run = Run<Kind::Board, false>}),
    GOHAN_ITEM(menu::MenuId::BackupBoardLoadAll, menu::Trigger{.run = Run<Kind::Board, true>}),
};
const core::Feature feature{"backup", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
void StopForExit() { stop.Set(); leaving.Set(); }
void ReleaseForExit() {
    if (!copy_gate.TryLock()) return; // 作業の中。stop を見て、自分で閉じる
    game::save_archive::Close();
    copy_gate.Unlock();
}
} // namespace gohan::features::backup
