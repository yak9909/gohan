#include "features/memory_dev/memory_dev.hpp"
#ifdef GOHAN_DEV
#include "core/files.hpp"
#include "core/jobs.hpp"
#include "game/memory_probe.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace gohan::features::memory_dev {
namespace {
constexpr const char *Title = "メモリの試験";
struct Job { bool allocators = false; std::string log; };
bool running = false, saved = false, listed = false;

void Save(const std::string &text) {
    char path[128];
    saved = core::files::CommonPath(path, sizeof(path), "memory_test.txt") &&
            core::files::WriteChecked(path, {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
}
void Work(void *context) {
    auto &job = *static_cast<Job *>(context);
    (job.allocators ? game::memory_probe::RunAllocators : game::memory_probe::Run)(job.log, Save);
}
void Done(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    running = false;
    std::vector<ui::lists::Row> rows;
    for (std::size_t at = 0, end; (end = job->log.find('\n', at)) != std::string::npos; at = end + 1)
        rows.push_back({.text = job->log.substr(at, end - at), .prefix = {}, .extra = {}});
    // ほかの機能の一覧は差し替えない。その時は SD の記録だけ。
    listed = !ui::native_panels::Catalog().InUse() && ui::native_panels::Catalog().Show(std::move(rows), {}, false);
    menu::PostText(Title, saved ? "結果を SD の gohan/common/memory_test.txt に書きました" : "結果を SD に書けませんでした", !saved);
}
menu::Result Start(bool allocators) {
    if (running) return menu::Result::Busy;
    if (listed) { // 前の結果を閉じる
        listed = false;
        if (ui::native_panels::Catalog().InUse()) { ui::native_panels::Catalog().Close(); return menu::Result::Ok; }
    }
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job{allocators, {}});
    if (!job) return menu::Result::Failed;
    running = core::jobs::Submit({job.get(), Work, Done, [](void *p) { delete static_cast<Job *>(p); }});
    if (!running) return menu::Result::Busy;
    job.release();
    return menu::Result::Ok;
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevMemoryRun, menu::Trigger{.run = [] { return Start(false); }}),
    GOHAN_ITEM(menu::MenuId::DevMemoryAllocators, menu::Trigger{.run = [] { return Start(true); }}),
};
} // namespace
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::memory_dev
#endif
