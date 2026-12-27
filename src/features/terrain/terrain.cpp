#include "features/terrain/terrain.hpp"
#ifdef GOHAN_DEV
#include "features/terrain/apply.hpp"
#include "features/terrain/editor.hpp"
#include "features/terrain/preview_rules.hpp"
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "game/player.hpp"
#include "game/terrain.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <new>
#include <string>

namespace gohan::features::terrain {
namespace {
constexpr const char *Title = "地形を替える";
constexpr const char *BeforeFile = "terrain_before.bin", *FirstFile = "terrain_first.bin";
bool wired = false, working = false;
core::input_block::Owner input_owner;
int column = 3, row = 3;
unsigned warned_cell = land::Cells, warned_number = land::Numbers; // 1 度知らせた区画と番号。同じ物をもう一度選んだら替える

const char *Reason(land::ReloadWhy why) {
    using land::ReloadWhy;
    switch (why) {
    case ReloadWhy::Player: return "立てる所がない";
    case ReloadWhy::Passage: return "外周の区画";
    case ReloadWhy::Building: return "建物の高さ";
    case ReloadWhy::Memory: return "メモリの空き";
    case ReloadWhy::Cells: return "準備中の区画";
    case ReloadWhy::Shadows: return "準備中の影";
    case ReloadWhy::Heaps: return "メモリの種類";
    default: return "使えない版";
    }
}
} // namespace
const char *Text(land::Refusal why) {
    using land::Refusal;
    switch (why) {
    case Refusal::NotInTown: return "村の屋外で使ってください";
    case Refusal::Moving: return "部屋の移動が終わってから使ってください";
    case Refusal::Online: return "通信中は替えられません";
    case Refusal::Saving: return "セーブが終わってから使ってください";
    case Refusal::Unsupported: return "村では使えない番号があります";
    default: return "部屋の移動を始められませんでした";
    }
}
namespace {
menu::Result Tell(const std::string &text, bool bad = false) {
    menu::PostText(Title, text.c_str(), bad);
    return bad ? menu::Result::Told : menu::Result::Ok;
}
struct Job {
    land::Map map{};
    land::Backup now{};
    std::array<std::string, land::Cells> names;
    std::array<std::uint32_t, land::Cells> sizes{};
    bool restore_first = false, restore = false; // 控えから戻す（どちらの控えか）
    bool read = true, kept = false;
    bool shown = false; // 地形エディターが、もう村で見せている
};
void GiveUp(const Job &job);
bool shown_busy();
bool ReadBackup(const char *name, const land::Backup &like, land::Map &out) {
    char path[128];
    if (!core::files::TitlePath(path, sizeof(path), name)) return false;
    const auto data = core::files::ReadChecked(path, sizeof(land::Backup));
    land::Backup b;
    if (!data || data.size != sizeof(b)) return false;
    std::memcpy(&b, data.data.get(), sizeof(b));
    if (!land::Usable(b, like.town)) return false;
    out = b.map;
    return true;
}
bool WriteBackup(const char *name, const land::Backup &b) {
    char path[128];
    return core::files::TitlePath(path, sizeof(path), name) && core::files::WriteChecked(path, {reinterpret_cast<const std::uint8_t *>(&b), sizeof(b)});
}
void Measure(void *context) {
    auto &job = *static_cast<Job *>(context);
    land::ModelBytes(job.names, job.sizes); // 読めなければ 0 が残り、Measured が断る
    // 初めの地形は 1 度だけ残す。前の地形は毎回入れ替える。
    land::Map first;
    job.kept = (ReadBackup(FirstFile, job.now, first) || WriteBackup(FirstFile, job.now)) && WriteBackup(BeforeFile, job.now);
}
void Discard(void *p) { delete static_cast<Job *>(p); working = false; }
bool Submit(std::unique_ptr<Job> job, void (*work)(void *), void (*done)(void *)) {
    working = core::jobs::Submit({job.get(), work, done, Discard});
    if (working) job.release();
    return working;
}
void Measured(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    working = false;
    if (std::find(job->sizes.begin(), job->sizes.end(), 0u) != job->sizes.end()) { Tell("地形のモデルの大きさを調べられませんでした", true); GiveUp(*job); return; }
    const auto need = land::Needed(job->sizes);
    char text[96];
    if (need > land::ModelMemory) {
        std::snprintf(text, sizeof(text), "地形が大きすぎて、村に入りません（%u%%）", unsigned(std::uint64_t(need) * 100 / land::ModelMemory));
        Tell(text, true);
        GiveUp(*job);
        return;
    }
    if (!job->kept) { Tell("前の地形をSDに残せなかったので、替えませんでした", true); GiveUp(*job); return; }
    if (land::Map now; job->shown && land::Read(now) && now == job->map) { Tell("地形を替えました"); return; }
    if (const auto why = land::Apply(job->map, job->sizes); why != land::Refusal::None) { Tell(Text(why), true); GiveUp(*job); }
}
// 大きさを調べて控えを取り、よければ替える。
menu::Result Begin(std::unique_ptr<Job> job) {
    for (unsigned i = 0; i < land::Cells; ++i) {
        if (!land::ForTown(land::Name(job->map[i]))) return Tell(Text(land::Refusal::Unsupported), true);
        job->names[i] = land::Name(job->map[i]);
    }
    return Submit(std::move(job), Measure, Measured) ? menu::Result::Ok : menu::Result::Busy;
}
std::unique_ptr<Job> NewJob(menu::Result &result) {
    result = menu::Result::Unsupported;
    if (!wired) return nullptr;
    result = menu::Result::Busy;
    if (working || land::Busy() || shown_busy()) return nullptr;
    if (const auto why = land::Ready(); why != land::Refusal::None) { result = Tell(Text(why), true); return nullptr; }
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job);
    result = menu::Result::Failed;
    if (!job || !land::Read(job->now.map) || !land::Town(job->now.town)) return nullptr;
    return job;
}
} // namespace
namespace {
// 地形エディターの分。けっていする前から村で見せ、けっていしなければ戻す。
Preview shown;
std::vector<std::uint32_t> bytes;
std::array<float, 3> stood{}; // 開いた時の、プレイヤーの場所。足元を替えると動く事があるので、戻す時に一緒に戻す
bool stood_known = false;
struct Village {
    static std::array<std::uint32_t, land::Cells> Sizes(const land::Map &map) {
        std::array<std::uint32_t, land::Cells> sizes{};
        for (unsigned i = 0; i < land::Cells; ++i) sizes[i] = map[i] < bytes.size() ? bytes[map[i]] : 0;
        return sizes;
    }
    static bool Free() { return !working && !land::Busy() && land::Ready() == land::Refusal::None; }
    static bool Read(land::Map &out) { return land::Read(out); }
    static land::ReloadWhy Why(const land::Map &now, const land::Map &next) { return land::CanLive(now, next); }
    static bool Fits(const land::Map &map) {
        const auto sizes = Sizes(map);
        return std::find(sizes.begin(), sizes.end(), 0u) == sizes.end() && land::Needed(sizes) <= land::ModelMemory;
    }
    static void Live(const land::Map &next) { if (!land::ApplyLive(next, Sizes(next))) shown.Again(); }
    static void Reload(const land::Map &next) { land::Apply(next, Sizes(next)); }
};
void StandBack() {
    auto *actor = game::player::LocalActor();
    if (!stood_known || !actor || land::LastReload() != land::ReloadWhy::None) return; // 部屋を読み直した時は、ゲームが置いた所のまま
    game::player::SetXZ(actor, stood[0], stood[2]);
    game::player::SetHeight(actor, stood[1]);
}
bool shown_busy() { return shown.Busy(); }
void GiveUp(const Job &job) {
    if (!job.shown) return;
    shown.Begin(job.now.map);
    shown.Cancel();
}
void StepPreview() {
    Village village;
    switch (shown.Step(village)) {
    case Preview::Event::None: break;
    case Preview::Event::Later: Tell("この区画は、その場では替えられません。けっていすると、部屋を読み直して替えます"); break;
    case Preview::Event::Restored: StandBack(); break;
    case Preview::Event::Commit: {
        menu::Result result;
        auto job = NewJob(result);
        if (!job) { Tell("今は替えられません。元の地形に戻します", true); shown.Begin(shown.First()); shown.Cancel(); break; }
        job->map = shown.Target();
        job->now.map = shown.First(); // 控えに残すのは、見せる前の地形
        job->shown = true;
        if (Begin(std::move(job)) != menu::Result::Ok) { shown.Begin(shown.First()); shown.Cancel(); }
    }
    }
}
} // namespace
namespace preview {
void Begin(const land::Map &now, const std::vector<std::uint32_t> &sizes) {
    bytes = sizes;
    stood_known = game::player::Position(stood);
    shown.Begin(now);
}
void Want(const land::Map &map) { shown.Want(map); }
void Keep() { shown.Keep(); }
void Cancel() { shown.Cancel(); }
bool Busy() { return shown.Busy(); }
} // namespace preview
namespace {
menu::Result Change(menu::u32 number) {
    menu::Result result;
    auto job = NewJob(result);
    if (!job) return result;
    const unsigned cell = land::At(unsigned(column), unsigned(row));
    const auto from = job->now.map[cell], to = std::uint16_t(number);
    if (number >= land::Numbers || !land::ForTown(land::Name(to))) return Tell(Text(land::Refusal::Unsupported), true);
    if (from == to) return Tell("今と同じ地形です", true);
    if (const unsigned why = land::Cautions(cell, from, to, land::Kind); why && (warned_cell != cell || warned_number != number)) {
        warned_cell = cell;
        warned_number = number;
        return Tell(std::string(why & land::Passage ? "ゲームが場所を調べるのに使う区画です。" : "海の向きを決める区画です。") +
                    "もう一度実行すると替えます", true);
    }
    warned_cell = land::Cells;
    job->map = job->now.map;
    job->map[cell] = to;
    return Begin(std::move(job));
}
void Load(void *context) {
    auto &job = *static_cast<Job *>(context);
    job.read = ReadBackup(job.restore_first ? FirstFile : BeforeFile, job.now, job.map);
}
void Loaded(void *context) {
    std::unique_ptr<Job> job(static_cast<Job *>(context));
    working = false;
    if (!job->read) { Tell("この村の、前の地形が残っていません", true); return; }
    if (job->map == job->now.map) { Tell("今と同じ地形です", true); return; }
    if (Begin(std::move(job)) == menu::Result::Busy) Tell("今は始められません。もう一度実行してください", true);
}
menu::Result Restore(bool first) {
    menu::Result result;
    auto job = NewJob(result);
    if (!job) return result;
    job->restore_first = first;
    return Submit(std::move(job), Load, Loaded) ? menu::Result::Ok : menu::Result::Busy;
}
void Sized(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    working = false;
    unsigned here = 0;
    const bool known = land::PlayerCell(here);
    char text[256];
    const auto room = land::ReadLiveRoom();
    std::snprintf(text, sizeof(text), "足元は 列%u 行%u 番号%X・村の地形は上限の%u%%・空き %u/%u/%u・準備 %u/%u/%u・影なし %u", known ? here % land::Width : 0, known ? here / land::Width : 0,
                  known ? unsigned(job->map[here]) : 0, unsigned(std::uint64_t(land::Needed(job->sizes)) * 100 / land::ModelMemory),
                  unsigned(room.models), unsigned(room.display), unsigned(room.shadows),
                  room.cells_ready, room.shadows_ready, room.two_at_once, room.bare);
    Tell(text);
}
menu::Result Show() {
    menu::Result result;
    auto job = NewJob(result);
    if (!job) return result;
    job->map = job->now.map;
    for (unsigned i = 0; i < land::Cells; ++i) job->names[i] = land::Name(job->map[i]);
    return Submit(std::move(job), [](void *p) {
        auto &j = *static_cast<Job *>(p);
        land::ModelBytes(j.names, j.sizes);
    }, Sized) ? menu::Result::Ok : menu::Result::Busy;
}
void Step() {
    if (!wired) return;
    const auto event = land::Step();
    const bool quiet = shown.Busy(); // 見せている間・戻している間は、終わるたびには知らせない
    if (quiet && event == land::Event::Cancelled) shown.Again();
    if (quiet && !land::Busy() && land::Ready() != land::Refusal::None) stood_known = false; // 部屋を離れた後は、元の場所へ動かさない
    StepPreview();
    core::input_block::Global().Set(input_owner, {land::Changing() ? core::input_block::group::Everything : 0, 0});
    switch (event) {
    case land::Event::None: break;
    case land::Event::Done:
        if (quiet) break;
        if (const auto why = land::LastReload(); why == land::ReloadWhy::None) Tell("地形を替えました");
        else Tell(std::string("部屋を読み直して、地形を替えました（") + Reason(why) + "）");
        break;
    case land::Event::Cancelled: if (!quiet) Tell("替える前に部屋の移動が進みました。地形は前のままです", true); break;
    case land::Event::Broken: Tell("地形は替わりましたが、地面が欠けています。部屋を移ると直ります", true); break;
    }
}
bool Wire() {
    editor::Wire();
    wired = core::input_block::Global().Acquire("terrain", input_owner) == core::input_block::Result::Ok && land::Wire(); // 使えない版では、その項目だけが「対応していない」になる
    const auto r = core::frame::Global().Add(Step, 49).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() { editor::Shutdown(); core::frame::Global().Remove(Step); land::Shutdown(); core::input_block::Global().Release(input_owner); wired = false; }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevTerrainEditor, menu::Mode{.open = editor::Open, .step = editor::Step, .close = editor::Close}),
    GOHAN_ITEM(menu::MenuId::DevTerrainShow, menu::Trigger{.run = Show}),
    GOHAN_ITEM(menu::MenuId::DevTerrainColumn, menu::SettingValue{.applied = [](menu::s32 v) { column = v; }}),
    GOHAN_ITEM(menu::MenuId::DevTerrainRow, menu::SettingValue{.applied = [](menu::s32 v) { row = v; }}),
    GOHAN_ITEM(menu::MenuId::DevTerrainChange, menu::Trigger{.run_with = Change}),
    GOHAN_ITEM(menu::MenuId::DevTerrainBefore, menu::Trigger{.run = [] { return Restore(false); }}),
    GOHAN_ITEM(menu::MenuId::DevTerrainFirst, menu::Trigger{.run = [] { return Restore(true); }}),
};
const core::Feature feature{"terrain", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::terrain
#endif
