#include "features/item_model/item_model.hpp"
#ifdef GOHAN_DEV
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "features/item_model/assignments.hpp"
#include "features/item_model/turner.hpp"
#include "game/catalog_guard.hpp"
#include "game/clock.hpp"
#include "game/game_sound.hpp"
#include "game/hook_batch.hpp"
#include "game/item_model.hpp"
#include "game/item_model_scale.hpp"
#include "game/item_model_stride.hpp"
#include "game/item_names.hpp"
#include "game/model_catalog.hpp"
#include "game/model_preview.hpp"
#include "game/romfs.hpp"
#include "game/turn_panel.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panel_input.hpp"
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
namespace panel = game::turn_panel;
constexpr const char *Title = "アイテムのモデル", *Folder = "models", *ListFile = "item_models.txt", *Original = "元のモデルに戻す";
constexpr std::size_t FileLimit = 256 * 1024;
constexpr unsigned SettleFrames = 8;            // 行を送っている間は読まない
constexpr std::uint32_t ScreenOwner = 1u << 7;  // カタログを開いている間の、下画面の持ち主
// カタログを出している間、ゲームへ渡さない物。カタログが使う A・B・十字・タッチは通し、プレイヤーの側を game::catalog_guard が止める。
namespace block = core::input_block;
constexpr block::Mask CatalogBlock = block::group::Everything & ~(block::part::A | block::part::B | block::group::DPad | block::part::Touch);
block::Owner input_owner;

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
struct Options { bool tidy = false, scale = false; }; // 頂点の並びが半端なモデルを直す / モデル全体の拡大を頂点へ移す
Options options;
constexpr const char *UnevenScale = "縦横で違う拡大は使えないので、等倍になります";
// SD のモデルを読む。作業のスレッドで。直せない物はそのまま返し、後の検査が断る。
core::files::Buffer ReadModel(const std::string &path, const Options &use, bool &uneven) {
    auto file = core::files::ReadAll(path.c_str(), FileLimit);
    uneven = file && use.scale && swap::MoveScale(file.data.get(), file.size) == swap::ScaleResult::Uneven;
    const auto room = file && use.tidy ? swap::StraightSize(file.data.get(), file.size) : 0;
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
// on は利用者が決めた「使ってよいか」。モデルが使えない・読めない時も、こちらからは変えない。
bool wired = false, on = false, loaded = false, reading = false, stale = false; // stale: 使っているモデルを合わせ直す
Assignments assignments;

// 使う物を 1 個ずつ読んで調べる。中身は調べたら捨て、控えだけを残す（持ち替えの時に読み直す）。
struct Load {
    bool with_list = false; // 残してある割り当てを先に読む
    Assignments list;
    std::size_t next = 0; // 次に読む割り当て
    swap::Model model;    // 読んだばかりの物
    std::string path;
    Options use;
    std::vector<swap::Source> good;
    std::vector<std::pair<std::uint16_t, std::string>> notes; // 使えない理由など
};
Assignments ReadList() {
    char path[96];
    if (!core::files::CommonPath(path, sizeof(path), ListFile)) return {};
    const auto text = core::files::ReadChecked(path, 8 * 1024);
    return text ? Assignments::Parse({reinterpret_cast<const char *>(text.data.get()), text.size}) : Assignments{};
}
void ReadModels(Load &job) {
    if (std::exchange(job.with_list, false)) job.list = ReadList();
    job.model = {};
    while (job.next < job.list.All().size() && !job.model.file) {
        const auto &a = job.list.All()[job.next++];
        job.model.id = a.id;
        job.path = PathOf(a.file);
        bool uneven = false;
        job.model.file = ReadModel(job.path, job.use, uneven);
        if (uneven) job.notes.emplace_back(a.id, UnevenScale);
        if (job.model.file) continue;
        std::uint64_t size = 0;
        core::files::ReadParts(job.path.c_str(), {}, &size);
        job.notes.emplace_back(a.id, std::string(!size ? "SDにファイルがありません" : size > FileLimit ? "256KBより大きいです" : "ファイルを読めません") + ": " + a.file);
    }
}
void UseModels(Load &job) {
    reading = false;
    if (!loaded) { assignments = job.list; loaded = true; }
    if (!on || stale) return; // 読んでいる間に変わった。Refresh がやり直す
    if (job.model.file) {
        swap::Inspect(job.model);
        if (job.model.report.problem) job.notes.emplace_back(job.model.id, Problem(job.model.report, job.use.tidy));
        else {
            job.model.ids = swap::SameModel(job.model.id);
            job.good.push_back(swap::Keep(job.model, std::move(job.path), job.use.tidy, job.use.scale));
        }
        job.model = {};
        if (job.next < job.list.All().size()) { // 続きを読む。頼めなければ、初めからやり直す
            reading = Submit<Load, ReadModels, UseModels>(std::unique_ptr<Load>(new (std::nothrow) Load(std::move(job))));
            stale = !reading;
            return;
        }
    }
    const auto count = job.good.size();
    // 写しを渡す。job.good の中は、読んだ中身がある間に取った物で、残すとヒープの続いた空きを分けてしまう。
    const auto result = swap::Use(job.good);
    if (result == game::Result::NotReady) { stale = true; return; } // ゲームが読み込んでいる最中
    for (const auto &[id, why] : job.notes) Tell(id, why.c_str());
    if (assignments.All().empty()) Tell("「モデルを選ぶ」で選ぶと替わります");
    else if (result != game::Result::Ok) Tell("モデルを替えられません", true);
    else if (count) Tell((std::to_string(count) + "個のモデルを使います。持ち替えると替わります").c_str());
}
bool StartLoad() {
    auto job = std::unique_ptr<Load>(new (std::nothrow) Load);
    if (!job) return false;
    job->with_list = !loaded;
    if (loaded) job->list = assignments;
    job->use = options;
    return reading = Submit<Load, ReadModels, UseModels>(std::move(job));
}
// 項目の ON・OFF と割り当てに、使っているモデルを合わせる。できるまで毎フレーム試し、できなくても項目は変えない。
void Refresh() {
    if (!stale || reading) return;
    stale = on ? !StartLoad() : swap::Use({}) == game::Result::NotReady;
}
menu::Result Set(bool value) {
    if (!wired) return menu::Result::Unsupported;
    on = value;
    stale = true;
    return menu::Result::Ok;
}
// 保存した値の戻しは起動の途中に来るので、接続は待たない。
template <bool Options::*Which> menu::Result SetOption(bool value) {
    if (std::exchange(options.*Which, value) != value && on) stale = true;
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
    else if (!on) Tell("「選んだモデルを使う」をONにすると替わります");
    if (on) stale = true;
}

// ---- モデルを選ぶ画面 ----
enum class Phase { Off, Listing, Opening, Shown };
Phase phase = Phase::Off;
std::uint16_t target = 0;
std::vector<std::string> files; // 一覧の 2 行目から
unsigned session = 0, settle = 0;
preview::Stage folder_stage = preview::Stage::Plain; // 対象のアイテムのフォルダに入れた物の見せ方
struct Stands { swap::Model a, b; } stands; // マネキンの頭。カタログを開いている間だけ持つ
Turner turner;
ui::native_panels::InputGate gate;
const char *problem = nullptr; // 選んでいる行の、使えない理由
int shown_row = -1;
bool fetching = false, screen_done = false, cancelled = false;
ui::NativeScreen screen(ScreenOwner, {ui::bottom_screen_lease::Acquire, ui::bottom_screen_lease::Release, ui::bottom_screen_lease::ResourcesReturned});

struct List { unsigned session = 0; bool with_list = false; Assignments list; std::string model; std::vector<std::string> names; Stands stands; std::vector<std::uint8_t> pictures; };
void ReadNames(List &job) {
    constexpr std::size_t StandLimit = 32 * 1024;
    job.stands.a.file = game::romfs::ReadAll("Ftr/Mannequin/mq_stndA.bcres", StandLimit);
    job.stands.b.file = game::romfs::ReadAll("Ftr/Mannequin/mq_stndB.bcres", StandLimit);
    job.pictures = panel::LoadPictures();
    if (job.with_list) job.list = ReadList();
    char folder[96];
    if (!core::files::CommonPath(folder, sizeof(folder), Folder)) return;
    const auto files_in = [](const std::string &path, bool create) {
        CTRPluginFramework::Directory directory;
        std::vector<std::string> names;
        if (CTRPluginFramework::Directory::Open(directory, path, create) == 0) directory.ListFiles(names);
        return names;
    };
    auto common = files_in(folder, true);
    // ほかのモデルの名前のフォルダは見ない。
    job.names = Assignments::Choices(job.model, job.model.empty() ? std::vector<std::string>{} : files_in(std::string(folder) + "/" + job.model, false), std::move(common), catalog::MaxRows - 1);
}
bool MenuIdle() { return !catalog::Present() && game::clock::MenuIdle(); }
void OpenList(List &job) {
    if (job.with_list && !loaded) { assignments = std::move(job.list); loaded = true; }
    if (phase != Phase::Listing || job.session != session) return;
    phase = Phase::Off;
    if (job.names.empty()) { Tell(("SDの gohan/common/models と、その中の " + job.model + " に bcres がありません").c_str(), true); return; }
    files = std::move(job.names);
    stands = std::move(job.stands);
    for (auto *stand : {&stands.a, &stands.b}) if (stand->file) swap::Inspect(*stand);
    panel::SetPictures(std::move(job.pictures));
    folder_stage = swap::StageOf(target);
    problem = nullptr;
    turner = {};
    gate.Filter(ui::input::Read(), true); // 開いた時に押していた物は、離すまで使わない
    int selected = -1;
    for (const auto same : swap::SameModel(target)) if (const auto *file = assignments.Find(same))
        if (const auto at = std::find(files.begin(), files.end(), *file); at != files.end()) selected = int(at - files.begin()) + 1;
    std::vector<std::string> rows{Original};
    for (const auto &name : files) rows.push_back(Assignments::Shown(name));
    if (!catalog::SetRows(std::move(rows), selected) || !screen.Begin({catalog::Request, MenuIdle}, game::clock::Room())) { Tell("今はカタログを開けません", true); return; }
    char name[96] = "", text[160];
    if (!game::items::SharedNames().NameUtf8(target, name, sizeof(name))) name[0] = '\0';
    std::snprintf(text, sizeof(text), "%04X %s（%s）に使うモデルを選びます", unsigned(target), name, job.model.c_str());
    Tell(text);
    phase = Phase::Opening;
}
menu::Result Open() {
    if (!wired) return menu::Result::Unsupported;
    if (phase != Phase::Off || catalog::Present() || screen.Busy() || !preview::Empty() || !panel::Idle()) return menu::Result::Busy;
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
    job->model = swap::ModelName(target);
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

struct Look { unsigned session = 0; int row = -1; Options use; std::string path; swap::Model model; };
// 選んでいる行の、使えない理由。上画面の左下に出す。出せない時だけ通知にする。
void Refuse(const char *why) {
    if (panel::Ready()) problem = why;
    else Tell(why, true);
}
void ReadLook(Look &job) { bool uneven; job.model.file = ReadModel(job.path, job.use, uneven); }
void ShowLook(Look &job) {
    fetching = false;
    if (job.session != session || job.row != catalog::Selected() || !catalog::Live() || !preview::Empty()) return; // 行が変わった
    if (!job.model.file) { Refuse("読めないか、256KBより大きいファイルです"); return; }
    swap::Inspect(job.model);
    if (job.model.report.problem) { Refuse(Problem(job.model.report, job.use.tidy)); return; }
    // 使えない組み合わせでも、見本は出す。見本を出せなくても、選ぶ事はできる
    if (swap::Fits(job.model, target)) catalog::Allow(true);
    else Refuse("この道具に要る骨かアニメが無いので、使えません");
    // 見せ方は、アイテムのフォルダに入っていればそのアイテムの物、直下の物は使う LUT から決める。
    const auto stage = files[std::size_t(job.row) - 1].find('/') != std::string::npos ? folder_stage : job.model.report.stage;
    const auto *stand = stage == preview::Stage::StandA ? &stands.a : stage == preview::Stage::StandB ? &stands.b : nullptr;
    if (preview::Build(job.model, stage, stand) != preview::Outcome::Ok) {
        if (!problem) Refuse("メモリが足りないので、見本を出せません");
        return;
    }
    constexpr std::uint16_t GameStart = 0xF1C7; // ゲームのカタログの、初めの向き
    turner.Reset(preview::Shape() == preview::Stage::Plain ? 0 : GameStart);
}
void StepLook() {
    const int row = catalog::Live() ? catalog::Selected() : -1;
    if (row != shown_row) {
        shown_row = row;
        settle = 0;
        problem = nullptr;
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
    job->use = options;
    job->path = PathOf(files[std::size_t(row) - 1]);
    if (Submit<Look, ReadLook, ShowLook>(std::move(job))) { fetching = true; ++settle; }
}
void StepTurn() {
    namespace sound = game::sound;
    const auto pad = gate.Filter(ui::input::Read(), ui::native_panels::PanelInput().Blocked()); // メニューを開いている間は触れない
    switch (turner.Step(pad, catalog::Live() && panel::Ready() && !cancelled, preview::Showing(), pad.touching && panel::HitTab(pad.x, pad.y))) {
    case Turner::Event::Opened: sound::Play(sound::TabOpen); break;
    case Turner::Event::Closed: sound::Play(sound::Cancel); break;
    case Turner::Event::Refused: sound::Play(sound::Invalid); break;
    case Turner::Event::None: break;
    }
    panel::Step(catalog::Live(), {turner.On(), turner.Pressed(), problem});
}
void StepScreen() {
    catalog::Step();
    const auto event = screen.Step(ui::bottom_screen_lease::Status(), game::clock::Room(), phase == Phase::Opening && !cancelled); // 要求の前にやめた時は、開かずに返す
    StepLook();
    StepTurn();
    preview::Step(catalog::Live(), turner.Current());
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
        stands = {};
        problem = nullptr;
    }
    const bool guard = phase == Phase::Opening || phase == Phase::Shown;
    game::catalog_guard::Step(guard);
    block::Global().Set(input_owner, {turner.Holds() && phase != Phase::Off ? block::group::Everything : guard ? CatalogBlock : 0, 0});
}
void Step() {
    swap::Trouble trouble;
    std::uint16_t id;
    while (swap::Take(trouble, id))
        Tell(id, trouble == swap::Trouble::NoRoom   ? "メモリが足りないので、元のモデルのままです"
                 : trouble == swap::Trouble::Unread ? "モデルを読み直せないので、元のモデルのままです"
                                                    : "この道具に要る骨かアニメが無いので、元のモデルのままです");
    if (!wired) return;
    swap::Step();
    Refresh();
    StepScreen();
}
bool Wire() {
    const auto r = core::frame::Global().Add(Step, 46).result;
    if (r != core::frame::Result::Queued && r != core::frame::Result::Unchanged) return false;
    // 使えない版では、項目が「対応していない」になる
    wired = swap::Wire([](const swap::Source &s) {
                bool uneven;
                return ReadModel(s.path, {s.tidy, s.scale}, uneven);
            }) == game::Result::Ok && catalog::Wire() == game::Result::Ok && preview::Wire() &&
            game::catalog_guard::Wire() && block::Global().Acquire("item model", input_owner) == block::Result::Ok;
    return true;
}
void Shutdown() {
    core::frame::Global().Remove(Step);
    on = false;
    game::PausedGame pause;
    block::Global().Release(input_owner);
    game::catalog_guard::Shutdown();
    preview::Shutdown();
    panel::Shutdown();
    catalog::Shutdown();
    swap::Shutdown();
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevItemPick, menu::Mode{.open = Open, .step = StepMode, .close = Close}),
    GOHAN_ITEM(menu::MenuId::DevItemModel, menu::Patch{.set = Set, .is_active = [] { return on; }}),
    GOHAN_ITEM(menu::MenuId::DevItemTidy, menu::Patch{.set = SetOption<&Options::tidy>, .is_active = [] { return options.tidy; }}),
    GOHAN_ITEM(menu::MenuId::DevItemScale, menu::Patch{.set = SetOption<&Options::scale>, .is_active = [] { return options.scale; }}),
};
const core::Feature feature{"item_model", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::item_model
#endif
