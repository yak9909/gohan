#include "features/switch_dev/switch_dev.hpp"
#ifdef GOHAN_DEV
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "game/player_switch.hpp"
#include "game/switch_watch.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panels.hpp"
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace gohan::features::switch_dev {
namespace {
constexpr const char *Title = "部屋を移る間の値";
std::unique_ptr<game::switch_watch::Log> log;
struct Job { std::string text, summary; bool ok = false; };

// ---- プレイヤーの切り替え ----
namespace swap = game::player_switch;
constexpr const char *SwapTitle = "プレイヤーを切り替える";
bool wired = false, picking = false;
std::uint32_t list = 0; // 自分が出した一覧の番号
std::string target;

const char *Text(swap::Reason why) {
    using swap::Reason;
    switch (why) {
    case Reason::Room: return "村の屋外で使ってください";
    case Reason::Moving: return "部屋の移動が終わってから使ってください";
    case Reason::Online: return "通信中は切り替えられません";
    case Reason::Backup: return "持ち物か服を一時的に預けている間は切り替えられません";
    case Reason::Files: return "手紙やデザインのデータを開いている間は切り替えられません";
    case Reason::Friends: return "ベストフレンドのデータが読み込まれていません";
    case Reason::FriendsChanged: return "ベストフレンドのデータに、保存していない変更があります";
    case Reason::Saving: return "セーブが終わってから使ってください";
    case Reason::Same: return "今のプレイヤーです";
    case Reason::Missing: return "その住人はいません";
    case Reason::Late: return "切り替える前に部屋の移動が進みました";
    default: return "部屋の移動を始められませんでした";
    }
}
menu::Result Pick() {
    auto &panel = ui::native_panels::Catalog();
    if (!wired) return menu::Result::Unsupported;
    if (picking && panel.Generation() == list) { panel.Close(); picking = false; return menu::Result::Ok; }
    if (panel.InUse() || swap::At() != swap::Stage::Idle) return menu::Result::Busy;
    std::vector<ui::lists::Row> rows;
    for (unsigned i = 0; i < swap::Residents; ++i) {
        auto who = swap::Read(i);
        rows.push_back({.text = who.exists ? std::move(who.name) : std::string("いません"), .prefix = {}, .extra = who.current ? "今" : ""});
    }
    if (!panel.Show(std::move(rows), {}, true)) return menu::Result::Busy;
    list = panel.Generation();
    picking = true;
    return menu::Result::Ok;
}
void StepPick() {
    auto &panel = ui::native_panels::Catalog();
    if (picking && panel.Generation() != list) picking = false; // ほかの機能が差し替えた
    if (!picking) return;
    const int row = panel.TakeDecision();
    if (row < 0) { if (!panel.InUse()) picking = false; return; }
    panel.Close();
    picking = false;
    target = swap::Read(unsigned(row)).name;
    if (const auto why = swap::Request(unsigned(row)); why != swap::Reason::None) menu::PostText(SwapTitle, Text(why), true);
}
void StepSwap() {
    switch (swap::Step()) {
    case swap::Event::None: break;
    case swap::Event::Done: menu::PostText(SwapTitle, (target + "に替わりました").c_str()); break;
    case swap::Event::Cancelled: menu::PostText(SwapTitle, (std::string("前の人のままです。") + Text(swap::Why())).c_str(), true); break;
    case swap::Event::LoadFailed: menu::PostText(SwapTitle, "ベストフレンドのデータを読めませんでした。セーブせずに終了してください", true); break;
    }
}
void Step() {
    if (game::switch_watch::Sample now; log && game::switch_watch::Read(now)) log->Add(now);
    if (wired) { StepPick(); StepSwap(); }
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
    wired = swap::Wire(); // 使えない版では、その項目だけが「対応していない」になる
    const auto r = core::frame::Global().Add(Step, 48).result;
    return r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
void Shutdown() { core::frame::Global().Remove(Step); wired = false; }
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevSwitchPlayer, menu::Trigger{.run = Pick}),
    GOHAN_ITEM(menu::MenuId::DevSwitchWatch, menu::Patch{.set = Set, .is_active = [] { return bool(log); }}),
};
const core::Feature feature{"switch_dev", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::switch_dev
#endif
