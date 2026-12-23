#include "features/item_model/item_model.hpp"
#ifdef GOHAN_DEV
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "game/hook_batch.hpp"
#include "game/item_model.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <CTRPluginFramework.hpp>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace gohan::features::item_model {
namespace {
namespace swap = game::item_model;
constexpr const char *Title = "アイテムのモデル";
constexpr std::size_t FileLimit = 256 * 1024, TotalLimit = 1024 * 1024;
constexpr unsigned MaxFiles = 32;
struct Job { std::vector<swap::Model> models; unsigned skipped = 0; };
bool wired = false, on = false, reading = false;

// 「3359.bcres」のような名前だけ。16 進 4 桁がアイテムの番号。
bool IdOf(const std::string &name, std::uint16_t &id) {
    if (name.size() != 10 || (name.compare(4, 6, ".bcres") && name.compare(4, 6, ".BCRES"))) return false;
    char *end = nullptr;
    const std::string digits = name.substr(0, 4);
    const auto value = std::strtoul(digits.c_str(), &end, 16);
    if (end != digits.c_str() + 4 || value < 0x2000 || value > 0x372A) return false;
    id = std::uint16_t(value);
    return true;
}
void Read(void *context) {
    auto &job = *static_cast<Job *>(context);
    char folder[96];
    CTRPluginFramework::Directory directory;
    if (!core::files::CommonPath(folder, sizeof(folder), "models") || CTRPluginFramework::Directory::Open(directory, folder, true) != 0) return;
    std::vector<std::string> names;
    directory.ListFiles(names);
    std::size_t total = 0;
    for (const auto &name : names) {
        swap::Model model;
        if (!IdOf(name, model.id)) continue;
        if (job.models.size() == MaxFiles) { ++job.skipped; continue; }
        model.file = core::files::ReadAll((std::string(folder) + "/" + name).c_str(), FileLimit);
        if (!model.file || total + model.file.size > TotalLimit) { ++job.skipped; continue; }
        total += model.file.size;
        job.models.push_back(std::move(model));
    }
}
void Tell(std::uint16_t id, const char *why) {
    char text[128];
    std::snprintf(text, sizeof(text), "%04X: %s", unsigned(id), why);
    menu::PostText(Title, text, true);
}
void Done(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    reading = false;
    if (!on) return;
    std::vector<swap::Model> good;
    for (auto &model : job->models) {
        swap::Inspect(model);
        if (model.report.problem) Tell(model.id, model.report.problem); else good.push_back(std::move(model));
    }
    if (job->skipped) menu::PostText(Title, (std::to_string(job->skipped) + "個は、読めないか大きすぎるので使いません").c_str(), true);
    const auto count = good.size();
    if (!count) { on = false; menu::PostText(Title, "使えるファイルがありません", true); return; }
    if (swap::Use(std::move(good)) != game::Result::Ok) { swap::Use({}); on = false; menu::PostText(Title, "モデルを替えられません", true); return; }
    menu::PostText(Title, (std::to_string(count) + "個のモデルを使います。持ち替えると替わります").c_str());
}
menu::Result Set(bool value) {
    if (!wired) return menu::Result::Unsupported;
    if (!value) {
        on = false;
        return swap::Use({}) == game::Result::Ok ? menu::Result::Ok : menu::Result::Failed;
    }
    if (reading) return menu::Result::Busy;
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job);
    if (!job) return menu::Result::Failed;
    reading = core::jobs::Submit({job.get(), Read, Done, [](void *p) { delete static_cast<Job *>(p); }});
    if (!reading) return menu::Result::Busy;
    job.release();
    on = true;
    return menu::Result::Ok;
}
void Step() {
    swap::Trouble trouble;
    std::uint16_t id;
    while (swap::Take(trouble, id))
        Tell(id, trouble == swap::Trouble::NoRoom ? "メモリが足りないので、元のモデルのままです" : "この道具に要る骨かアニメが無いので、元のモデルのままです");
}
bool Wire() {
    const auto r = core::frame::Global().Add(Step, 46).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    wired = swap::Wire() == game::Result::Ok;
    return true; // 使えない版では、項目が「対応していない」になる
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    on = false;
    game::PausedGame pause;
    swap::Shutdown();
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevItemModel, menu::Patch{.set = Set, .is_active = [] { return on; }}),
};
const core::Feature feature{"item_model", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::item_model
#endif
