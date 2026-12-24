#include "features/item_model/item_model.hpp"
#ifdef GOHAN_DEV
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "features/item_model/assignments.hpp"
#include "game/clock.hpp"
#include "game/hook_batch.hpp"
#include "game/item_model.hpp"
#include "game/item_model_stride.hpp"
#include "game/item_names.hpp"
#include "game/model_catalog.hpp"
#include "game/model_preview.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_screen.hpp"
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace gohan::features::item_model {
namespace {
namespace swap = game::item_model;
namespace catalog = game::model_catalog;
namespace preview = game::model_preview;
constexpr const char *Title = "アイテムのモデル", *Folder = "models", *ListFile = "item_models.txt", *Original = "元のモデルに戻す";
constexpr std::size_t FileLimit = 256 * 1024, TotalLimit = 1024 * 1024;
constexpr unsigned SettleFrames = 8;            // 行を送っている間は読まない
constexpr std::uint32_t ScreenOwner = 1u << 7;  // カタログを開いている間の、下画面の持ち主

void Tell(const char *text, bool red = false) { menu::PostText(Title, text, red); }
void Tell(std::uint16_t id, const char *why) {
    char text[128];
    std::snprintf(text, sizeof(text), "%04X: %s", unsigned(id), why);
    Tell(text, true);
}
std::string PathOf(const std::string &file) {
    char folder[96];
    return core::files::CommonPath(folder, sizeof(folder), Folder) ? std::string(folder) + "/" + file : std::string{};
}
bool tidy = false; // 頂点の並びが半端なモデルを、読む時に直す
// SD のモデルを読む。作業のスレッドで。直せない物はそのまま返し、後の検査が断る。
core::files::Buffer ReadModel(const std::string &path, bool straighten) {
    auto file = core::files::ReadAll(path.c_str(), FileLimit);
    const auto room = file && straighten ? swap::StraightSize(file.data.get(), file.size) : 0;
    if (!room) return file;
    core::files::Buffer out;
    out.data.reset(new (std::nothrow) std::uint8_t[room]);
    if (out.data) out.size = swap::Straighten(file.data.get(), file.size, out.data.get(), room);
    return out.size ? std::move(out) : std::move(file);
}
const char *Problem(const swap::Report &report, bool straighten) {
    if (!report.uneven_stride) return report.problem;
    return straighten ? "頂点の並びを直せませんでした" : "頂点の並びが半端です。「並びを自動で直す」をONにしてください";
}
// 作業のスレッドで work、ゲームのスレッドで done。渡した物は、受け取られなかった時も返る。
template <class T, void (*Work)(T &), void (*Done)(T &)> bool Submit(std::unique_ptr<T> job) {
    if (!job || !core::jobs::Submit({job.get(), [](void *p) { Work(*static_cast<T *>(p)); },
                                     [](void *p) { const std::unique_ptr<T> own(static_cast<T *>(p)); Done(*own); }, [](void *p) { delete static_cast<T *>(p); }})) return false;
    job.release();
    return true;
}

// ---- 使うモデル ----
bool wired = false, on = false, loaded = false, reading = false, again = false;
Assignments assignments;

struct Load {
    bool with_list = false; // 残してある割り当てを先に読む
    Assignments list;
    std::vector<swap::Model> models;
    bool tidy = false;
    struct Skipped { std::uint16_t id; const char *why; std::string file; };
    std::vector<Skipped> skipped;
};
Assignments ReadList() {
    char path[96];
    if (!core::files::CommonPath(path, sizeof(path), ListFile)) return {};
    const auto text = core::files::ReadChecked(path, 8 * 1024);
    return text ? Assignments::Parse({reinterpret_cast<const char *>(text.data.get()), text.size}) : Assignments{};
}
void ReadModels(Load &job) {
    if (job.with_list) job.list = ReadList();
    std::size_t total = 0;
    for (const auto &a : job.list.All()) {
        swap::Model model;
        model.id = a.id;
        const auto path = PathOf(a.file);
        model.file = ReadModel(path, job.tidy);
        if (!model.file) {
            std::uint64_t size = 0;
            core::files::ReadParts(path.c_str(), {}, &size);
            job.skipped.push_back({a.id, !size ? "SDにファイルがありません" : size > FileLimit ? "256KBより大きいです" : "ファイルを読めません", a.file});
            continue;
        }
        if (total + model.file.size > TotalLimit) { job.skipped.push_back({a.id, "全部で1MBを超えるので使えません", a.file}); continue; }
        total += model.file.size;
        job.models.push_back(std::move(model));
    }
}
bool StartLoad();
void UseModels(Load &job) {
    reading = false;
    if (job.with_list) { assignments = std::move(job.list); loaded = true; }
    if (std::exchange(again, false) && StartLoad()) return; // 読んでいる間に選び直した
    if (!on) return;
    std::vector<swap::Model> good;
    for (auto &model : job.models) {
        swap::Inspect(model);
        if (model.report.problem) { Tell(model.id, Problem(model.report, job.tidy)); continue; }
        model.ids = swap::SameModel(model.id);
        good.push_back(std::move(model));
    }
    for (const auto &s : job.skipped) Tell(s.id, (std::string(s.why) + ": " + s.file).c_str());
    const auto count = good.size();
    if (!count && assignments.All().empty()) Tell("先に「モデルを選ぶ」で選んでください", true);
    const auto result = swap::Use(std::move(good));
    if (!count || result != game::Result::Ok) {
        if (count) Tell("モデルを替えられません", true);
        swap::Use({});
        on = false;
        return;
    }
    Tell((std::to_string(count) + "個のモデルを使います。持ち替えると替わります").c_str());
}
bool StartLoad() {
    auto job = std::unique_ptr<Load>(new (std::nothrow) Load);
    if (!job) return false;
    job->with_list = !loaded;
    if (loaded) job->list = assignments;
    job->tidy = tidy;
    return reading = Submit<Load, ReadModels, UseModels>(std::move(job));
}
menu::Result Set(bool value) {
    if (!wired) return menu::Result::Unsupported;
    if (!value) {
        const auto result = swap::Use({});
        if (result == game::Result::Ok) on = false;
        return result == game::Result::Ok ? menu::Result::Ok : menu::Result::Failed;
    }
    if (reading) return menu::Result::Busy;
    if (!StartLoad()) return menu::Result::Busy;
    on = true;
    return menu::Result::Ok;
}

// 使っている間なら、読み直して効かせる。保存した値の戻しは起動の途中に来るので、接続は待たない。
menu::Result SetTidy(bool value) {
    if (std::exchange(tidy, value) == value || !on) return menu::Result::Ok;
    if (reading) again = true;
    else if (!StartLoad()) Tell("モデルを読み直せませんでした。「選んだモデルを使う」を入れ直してください", true);
    return menu::Result::Ok;
}

struct Save { std::string text; bool ok = false; };
void WriteList(Save &job) {
    char path[96];
    job.ok = core::files::CommonPath(path, sizeof(path), ListFile) &&
             core::files::WriteChecked(path, {reinterpret_cast<const std::uint8_t *>(job.text.data()), job.text.size()});
}
void Saved(Save &job) { if (!job.ok) Tell("選んだモデルをSDに残せませんでした", true); }

// 決めた行を反映する。同じモデルを使う番号には、後から選んだ方を使う。
void Assign(std::uint16_t id, const std::string *file) {
    bool changed = false;
    auto next = assignments;
    for (const auto same : swap::SameModel(id)) changed = next.Remove(same) || changed;
    if (file && !next.Set(id, *file)) { Tell("選べるのは32個までです", true); return; }
    if (!file && !changed) { Tell("もともと元のモデルです"); return; }
    assignments = std::move(next);
    auto job = std::unique_ptr<Save>(new (std::nothrow) Save{assignments.Text()});
    if (!Submit<Save, WriteList, Saved>(std::move(job))) Tell("選んだモデルをSDに残せませんでした", true);
    if (!file) Tell("元のモデルに戻します。持ち替えると戻ります");
    if (assignments.All().empty()) { if (on && swap::Use({}) == game::Result::Ok) on = false; return; }
    if (!file && !on) return;
    on = true;
    if (reading) again = true;
    else if (!StartLoad()) { on = false; Tell("モデルを読めませんでした。もう一度ONにしてください", true); }
}

// ---- モデルを選ぶ画面 ----
enum class Phase { Off, Listing, Opening, Shown };
Phase phase = Phase::Off;
std::uint16_t target = 0;
std::vector<std::string> files; // 一覧の 2 行目から
unsigned session = 0, settle = 0;
int shown_row = -1;
bool fetching = false, screen_done = false, cancelled = false;
ui::NativeScreen screen(ScreenOwner, {ui::bottom_screen_lease::Acquire, ui::bottom_screen_lease::Release, ui::bottom_screen_lease::ResourcesReturned});

struct List { unsigned session = 0; bool with_list = false; Assignments list; std::vector<std::string> names; };
void ReadNames(List &job) {
    if (job.with_list) job.list = ReadList();
    char folder[96];
    CTRPluginFramework::Directory directory;
    if (!core::files::CommonPath(folder, sizeof(folder), Folder) || CTRPluginFramework::Directory::Open(directory, folder, true) != 0) return;
    directory.ListFiles(job.names);
    std::erase_if(job.names, [](const std::string &name) { return !Assignments::ValidFile(name); });
    std::sort(job.names.begin(), job.names.end());
    if (job.names.size() > catalog::MaxRows - 1) job.names.resize(catalog::MaxRows - 1);
}
bool MenuIdle() { return !catalog::Present() && game::clock::MenuIdle(); }
void OpenList(List &job) {
    if (job.with_list && !loaded) { assignments = std::move(job.list); loaded = true; }
    if (phase != Phase::Listing || job.session != session) return;
    phase = Phase::Off;
    if (job.names.empty()) { Tell("SDの gohan/common/models に bcres がありません", true); return; }
    files = std::move(job.names);
    int selected = -1;
    for (const auto same : swap::SameModel(target)) if (const auto *file = assignments.Find(same))
        if (const auto at = std::find(files.begin(), files.end(), *file); at != files.end()) selected = int(at - files.begin()) + 1;
    std::vector<std::string> rows{Original};
    for (const auto &name : files) rows.push_back(name.substr(0, name.size() - 6)); // 「.bcres」は出さない
    if (!catalog::SetRows(std::move(rows), selected) || !screen.Begin({catalog::Request, MenuIdle}, game::clock::Room())) { Tell("今はカタログを開けません", true); return; }
    char name[96] = "", text[160];
    if (!game::items::SharedNames().NameUtf8(target, name, sizeof(name))) name[0] = '\0';
    std::snprintf(text, sizeof(text), "%04X %s に使うモデルを選びます", unsigned(target), name);
    Tell(text);
    phase = Phase::Opening;
}
menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    if (phase != Phase::Off || catalog::Present() || screen.Busy() || !preview::Empty()) return menu::Result::Busy;
    menu::s32 value = 0;
    if (!menu::ReadSetting(static_cast<menu::u16>(menu::MenuId::ItemsDropItem), value) || !Assignments::ValidId(value)) {
        Tell("先に「ドロップアイテム」にアイテムのIDを入れてください", true);
        return menu::Result::Failed;
    }
    if (!swap::Supports(std::uint16_t(value))) {
        Tell(std::uint16_t(value), "モデルを替えられるのは、道具・かぶり物・アクセサリーだけです");
        return menu::Result::Failed;
    }
    target = std::uint16_t(value);
    game::items::SharedNames().Request();
    auto job = std::unique_ptr<List>(new (std::nothrow) List);
    if (!job) return menu::Result::Failed;
    job->session = ++session;
    job->with_list = !loaded;
    if (!Submit<List, ReadNames, OpenList>(std::move(job))) return menu::Result::Busy;
    shown_row = -1;
    settle = 0;
    screen_done = cancelled = false;
    phase = Phase::Listing;
    return menu::Result::Ok;
}
void Close() {
    cancelled = true;
    if (phase == Phase::Listing) phase = Phase::Off; // 一覧を読み終わっても開かない
    catalog::Close();
}
bool StepMode() { return phase != Phase::Off; } // 閉じ終わったら、項目も閉じた扱いになる

struct Look { unsigned session = 0; int row = -1; bool tidy = false; std::string path; swap::Model model; };
void ReadLook(Look &job) { job.model.file = ReadModel(job.path, job.tidy); }
void ShowLook(Look &job) {
    fetching = false;
    if (job.session != session || job.row != catalog::Selected() || !catalog::Live() || !preview::Empty()) return; // 行が変わった
    if (!job.model.file) { Tell("読めないか、256KBより大きいファイルです", true); return; }
    swap::Inspect(job.model);
    if (job.model.report.problem) { Tell(Problem(job.model.report, job.tidy), true); return; }
    // 使えない組み合わせでも、見本は出す。見本を出せなくても、選ぶ事はできる
    if (swap::Fits(job.model, target)) catalog::Allow(true);
    else Tell("この道具に要る骨かアニメが無いので、使えません", true);
    if (preview::Build(job.model) != preview::Outcome::Ok) Tell("メモリが足りないので、見本を出せません", true);
}
void StepLook() {
    const int row = catalog::Live() ? catalog::Selected() : -1;
    if (row != shown_row) {
        shown_row = row;
        settle = 0;
        preview::Drop();
        if (row == 0) catalog::Allow(true);
    }
    if (row <= 0 || std::size_t(row) > files.size() || settle > SettleFrames) return;
    if (settle < SettleFrames) { ++settle; return; }
    if (fetching || !preview::Empty()) return; // 前の物が片付くのを待つ
    auto job = std::unique_ptr<Look>(new (std::nothrow) Look);
    if (!job) return;
    job->session = session;
    job->row = row;
    job->tidy = tidy;
    job->path = PathOf(files[std::size_t(row) - 1]);
    if (Submit<Look, ReadLook, ShowLook>(std::move(job))) { fetching = true; ++settle; }
}
void StepScreen() {
    catalog::Step();
    const auto event = screen.Step(ui::bottom_screen_lease::Status(), game::clock::Room(), phase == Phase::Opening && !cancelled); // 要求の前にやめた時は、開かずに返す
    StepLook();
    preview::Step(catalog::Live());
    if (event == ui::NativeScreen::Event::Failed && !cancelled) Tell("カタログを開けませんでした", true);
    if (event != ui::NativeScreen::Event::None) screen_done = true;
    if (phase == Phase::Opening && catalog::Present()) phase = Phase::Shown;
    if (phase != Phase::Off && phase != Phase::Listing && screen_done && !catalog::Present()) {
        phase = Phase::Off;
        if (int row = -1; catalog::TakeResult(row) && row >= 0) {
            const std::string file = row > 0 && std::size_t(row) <= files.size() ? files[std::size_t(row) - 1] : std::string{};
            Assign(target, row > 0 ? &file : nullptr);
        }
        catalog::Clear();
        std::vector<std::string>().swap(files);
    }
}
void Step() {
    swap::Trouble trouble;
    std::uint16_t id;
    while (swap::Take(trouble, id))
        Tell(id, trouble == swap::Trouble::NoRoom ? "メモリが足りないので、元のモデルのままです" : "この道具に要る骨かアニメが無いので、元のモデルのままです");
    if (wired) StepScreen();
}
bool Wire() {
    const auto r = core::frame::Global().Add(Step, 46).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    // 使えない版では、項目が「対応していない」になる
    wired = swap::Wire() == game::Result::Ok && catalog::Wire() == game::Result::Ok && preview::Wire();
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    on = false;
    game::PausedGame pause;
    preview::Shutdown();
    catalog::Shutdown();
    swap::Shutdown();
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevItemPick, menu::Mode{.open = Open, .step = StepMode, .close = Close}),
    GOHAN_ITEM(menu::MenuId::DevItemModel, menu::Patch{.set = Set, .is_active = [] { return on; }}),
    GOHAN_ITEM(menu::MenuId::DevItemTidy, menu::Patch{.set = SetTidy, .is_active = [] { return tidy; }}),
};
const core::Feature feature{"item_model", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::item_model
#endif
