#include "features/switch_dev/switch_dev.hpp"
#ifdef GOHAN_DEV
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "game/switch_watch.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <memory>
#include <new>
#include <string>

namespace gohan::features::switch_dev {
namespace {
constexpr const char *Title = "部屋を移る間の値";
std::unique_ptr<game::switch_watch::Log> log;
struct Job { std::string text, summary; bool ok = false; };

void Step() {
    if (game::switch_watch::Sample now; log && game::switch_watch::Read(now)) log->Add(now);
}
void Save(void *context) {
    auto &job = *static_cast<Job *>(context);
    char path[128];
    job.ok = core::files::CommonPath(path, sizeof(path), "player_switch.txt") &&
             core::files::WriteChecked(path, {reinterpret_cast<const std::uint8_t *>(job.text.data()), job.text.size()});
}
void Saved(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    menu::PostText(Title, job->ok ? job->summary.c_str() : "結果を SD に書けませんでした", !job->ok);
}
menu::Result Set(bool on) {
    if (on == bool(log)) return menu::Result::Ok;
    if (on) {
        log.reset(new (std::nothrow) game::switch_watch::Log);
        return log ? menu::Result::Ok : menu::Result::Failed;
    }
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job);
    if (!job) return menu::Result::Failed;
    job->text = log->Text();
    job->summary = "間の時 " + std::to_string(log->Times()) + "回・最長 " + std::to_string(log->Longest()) + "フレーム・残っている物 " + std::to_string(log->Dirty());
    if (!core::jobs::Submit({job.get(), Save, Saved, [](void *p) { delete static_cast<Job *>(p); }})) return menu::Result::Busy;
    job.release();
    log.reset();
    return menu::Result::Ok;
}
bool Wire() {
    const auto r = core::frame::Global().Add(Step, 48).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() { core::frame::Global().Remove(Step); }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevSwitchWatch, menu::Patch{.set = Set, .is_active = [] { return bool(log); }}),
};
const core::Feature feature{"switch_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::switch_dev
#endif
