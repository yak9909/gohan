#include "features/terrain/terrain.hpp"
#ifdef GOHAN_DEV
#include "features/terrain/apply.hpp"
#include "features/terrain/editor.hpp"
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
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
namespace land = game::terrain;
constexpr const char *Title = "地形を替える";
constexpr const char *BeforeFile = "terrain_before.bin", *FirstFile = "terrain_first.bin";
bool wired = false, working = false;
int column = 3, row = 3;
unsigned warned_cell = land::Cells, warned_number = land::Numbers; // 1 度知らせた区画と番号。同じ物をもう一度選んだら替える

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
    std::array<std::string, land::Cells> paths;
    std::array<std::uint32_t, land::Cells> sizes{};
    bool restore_first = false, restore = false; // 控えから戻す（どちらの控えか）
    bool read = true, kept = false;
};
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
    for (unsigned i = 0; i < land::Cells; ++i) job.sizes[i] = land::ModelBytes(job.paths[i].c_str());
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
    if (std::find(job->sizes.begin(), job->sizes.end(), 0u) != job->sizes.end()) { Tell("地形のモデルの大きさを調べられませんでした", true); return; }
    const auto need = land::Needed(job->sizes);
    char text[96];
    if (need > land::ModelMemory) {
        std::snprintf(text, sizeof(text), "地形が大きすぎて、村に入りません（%u%%）", unsigned(std::uint64_t(need) * 100 / land::ModelMemory));
        Tell(text, true);
        return;
    }
    if (!job->kept) { Tell("前の地形をSDに残せなかったので、替えませんでした", true); return; }
    if (const auto why = land::Apply(job->map); why != land::Refusal::None) Tell(Text(why), true);
}
// 大きさを調べて控えを取り、よければ替える。
menu::Result Begin(std::unique_ptr<Job> job) {
    for (unsigned i = 0; i < land::Cells; ++i) {
        if (!land::ForTown(land::Name(job->map[i]))) return Tell(Text(land::Refusal::Unsupported), true);
        job->paths[i] = land::ModelPath(job->map[i]);
    }
    return Submit(std::move(job), Measure, Measured) ? menu::Result::Ok : menu::Result::Busy;
}
std::unique_ptr<Job> NewJob(menu::Result &result) {
    result = menu::Result::Unsupported;
    if (!wired) return nullptr;
    result = menu::Result::Busy;
    if (working || land::Busy()) return nullptr;
    if (const auto why = land::Ready(); why != land::Refusal::None) { result = Tell(Text(why), true); return nullptr; }
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job);
    result = menu::Result::Failed;
    if (!job || !land::Read(job->now.map) || !land::Town(job->now.town)) return nullptr;
    return job;
}
} // namespace
menu::Result ApplyMap(const land::Map &map) {
    menu::Result result;
    auto job = NewJob(result);
    if (!job) return result;
    job->map = map;
    return Begin(std::move(job));
}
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
    char text[128];
    std::snprintf(text, sizeof(text), "足元は 列%u 行%u 番号%X・村の地形は上限の%u%%", known ? here % land::Width : 0, known ? here / land::Width : 0,
                  known ? unsigned(job->map[here]) : 0, unsigned(std::uint64_t(land::Needed(job->sizes)) * 100 / land::ModelMemory));
    Tell(text);
}
menu::Result Show() {
    menu::Result result;
    auto job = NewJob(result);
    if (!job) return result;
    job->map = job->now.map;
    for (unsigned i = 0; i < land::Cells; ++i) job->paths[i] = land::ModelPath(job->map[i]);
    return Submit(std::move(job), [](void *p) {
        auto &j = *static_cast<Job *>(p);
        for (unsigned i = 0; i < land::Cells; ++i) j.sizes[i] = land::ModelBytes(j.paths[i].c_str());
    }, Sized) ? menu::Result::Ok : menu::Result::Busy;
}
void Step() {
    if (!wired) return;
    switch (land::Step()) {
    case land::Event::None: break;
    case land::Event::Done: Tell("地形を替えました"); break;
    case land::Event::Cancelled: Tell("替える前に部屋の移動が進みました。地形は前のままです", true); break;
    }
}
bool Wire() {
    editor::Wire();
    wired = land::Wire(); // 使えない版では、その項目だけが「対応していない」になる
    const auto r = core::frame::Global().Add(Step, 49).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() { editor::Shutdown(); core::frame::Global().Remove(Step); wired = false; }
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
