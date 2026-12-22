#include "world/preview.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "game/building_preview.hpp"
#include "game/scene_native.hpp"
#include "world/fgobj_draw_hook.hpp"
#include "world/frame_order.hpp"
#include "world/scene_resources.hpp"
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

namespace gohan::world::Preview {
namespace {
namespace pv = game::preview;
using Native = game::scene::Native;
constexpr std::uint32_t InstanceBytes = 0x8000, ParentReserve = 0xC000;
constexpr unsigned MaxSizes = 256, TeardownFrames = 2;
constexpr unsigned PrefetchLooks = 8; // 先読みで、1 フレームに覚えているかを見る種類の数

struct Session {
    Native native;
    SceneResources resources{native};
    std::uint16_t id = 0;
    unsigned x = 0, y = 0, quiet = 0;
    bool translucent = false, submitted = false; // submitted: 一度でもゲームの描画へ出した
    pv::Translucent tint;
    game::instance::Matrix matrix{};
};
struct Job { pv::Source source; };
// 引いた大きさ。役場・駅は同じ番号でも村の見た目でモデルが変わるので、モデル名で覚える。
struct Sizes { char model[48]; std::uint32_t bytes[pv::Files]; bool ok; };

const void *owner_ = nullptr;
bool want = false, registered = false, wired = false, resolving = false;
std::uint16_t want_id = 0;
unsigned want_x = 0, want_y = 0;
std::vector<Sizes> sizes; // 引いた大きさの記憶（村の外へ出ても残す）
std::vector<std::uint16_t> prefetch;
std::size_t prefetch_at = 0;
std::unique_ptr<Session> session;
std::uint8_t alpha_ = 0xA0, wave_ = 0x40, speed_ = 11;
unsigned phase = 0;
Status status;

const Sizes *Find(const char *model) {
    for (const auto &s : sizes) if (!std::strcmp(s.model, model)) return &s;
    return nullptr;
}
void Remember(const pv::Source &source) {
    if (Find(source.model)) return;
    if (sizes.size() >= MaxSizes) sizes.erase(sizes.begin());
    Sizes s{};
    std::memcpy(s.model, source.model, sizeof(s.model));
    std::memcpy(s.bytes, source.sizes, sizeof(s.bytes));
    s.ok = source.ok;
    sizes.push_back(s);
}
// 頼めなかった時（作業の列が満杯・競合）は、次のフレームに呼び手がもう一度頼む。
void Resolve(const char *model) {
    if (resolving) return;
    auto *job = new (std::nothrow) Job;
    if (!job) return;
    pv::Paths(model, job->source);
    resolving = core::jobs::Submit({job, [](void *p) { pv::ResolveSizes(static_cast<Job *>(p)->source); },
        [](void *p) { auto *j = static_cast<Job *>(p); Remember(j->source); resolving = false; delete j; },
        [](void *p) { delete static_cast<Job *>(p); }});
    if (!resolving) delete job;
}
game::scene::Plan PlanFor(const pv::Source &s) {
    game::scene::Plan p;
    std::uint32_t total = 0;
    for (unsigned i = 0; i < pv::Files; ++i) { p.files.push_back({s.paths[i], s.sizes[i]}); total += s.sizes[i]; }
    p.model = s.model;
    p.model_file = pv::ModelFile;
    // ゲームの公共事業のプレビューと同じ順: モデル単体 → LUT と結ぶ → テクスチャ単体 → テクスチャと結ぶ。
    p.links = {{pv::ModelFile, pv::LutFile}, {pv::ModelFile, pv::TextureFile}};
    // 資源のヒープは「ファイルの合計 × 1.5 + 16 KB」（親ヒープの連続した塊に作れる大きさにする）。
    p.resource_bytes = total + total / 2 + 0x4000;
    p.instance_bytes = InstanceBytes;
    p.reserve_bytes = ParentReserve;
    p.kind = game::scene::ModelKind::ModelOrSkeletal;
    return p;
}
// 先読みを 1 つ進める。ほかの読み込み（建物の形など）が並んでいる間は譲る。
void StepPrefetch() {
    if (resolving || core::jobs::Global().Pending()) return;
    for (unsigned looks = 0; looks < PrefetchLooks && prefetch_at < prefetch.size(); ++looks) {
        char model[48];
        if (pv::ModelName(prefetch[prefetch_at], model) && !Find(model)) { Resolve(model); return; } // 覚えたら次の回に進む
        ++prefetch_at;
    }
}
void Step();
bool Register() {
    if (registered) return true;
    const auto r = core::frame::Global().Add(Step, order::Preview).result;
    registered = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
    return registered;
}
// 表示を 1 フレーム進める。true = 頼まれた種類の大きさを待っている（先読みを挟まない）。
bool StepShown(bool active) {
    if (session) {
        auto &s = *session;
        // 読み込みの途中は切れ目まで進める。種類が変わった・止める時は、出すのをやめて数フレーム後に返す
        // （ゲームの公共事業のプレビューは、最後に出した 1 フレーム後に壊す。こちらは 2 フレーム）。
        // まだ一度も出していなければ、描いている途中の参照が無いので待たない。
        if (!active || s.id != want_id) {
            if (s.resources.Loading()) s.resources.Step();
            if (!s.resources.Loading() && (!s.submitted || ++s.quiet >= TeardownFrames)) {
                s.resources.Cancel();
                session.reset();
            }
            return false;
        }
        s.quiet = 0;
        // 読み終えた次のフレームで、3 本の準備とモデルを探す所までを続けて行う。
        const bool setup = s.resources.State() == SceneResources::Stage::Setup;
        s.resources.Step();
        while (setup && (s.resources.State() == SceneResources::Stage::Setup ||
                         s.resources.State() == SceneResources::Stage::Find)) s.resources.Step();
        const auto stage = s.resources.State();
        status.id = s.id;
        status.failed = stage == SceneResources::Stage::Failed;
        status.failure = unsigned(s.resources.Failure());
        status.ready = stage == SceneResources::Stage::Ready;
        if (!status.ready) return false;
        if (!s.translucent) {
            std::uintptr_t mats[32];
            const auto n = s.native.Materials(mats, 32);
            pv::MakeTranslucent(mats, n, alpha_, s.tint);
            s.translucent = true;
        }
        pv::Pose(want_id, want_x, want_y, s.matrix);
        phase += speed_;
        const float t = float(phase % 1000u) * (6.2831853f / 1000.0f);
        int a = int(alpha_) + int(std::sin(t) * float(wave_));
        pv::SetAlpha(s.tint, std::uint8_t(a < 0 ? 0 : a > 255 ? 255 : a));
        // 体をゲームの描画へ出す（材質は層 1。村の物体の後に描かれ、マイデザインの上に重なる）。
        s.submitted = true;
        s.native.Submit(s.matrix);
        return false;
    }
    if (!active) return false;
    status = {}; status.id = want_id;
    char model[48];
    if (!pv::ModelName(want_id, model)) { status.unavailable = true; return false; } // fobj_ / sobj_ でない
    const auto *known = Find(model);
    if (!known) { Resolve(model); return true; }
    if (!known->ok) { status.unavailable = true; return false; }
    pv::Source source;
    pv::Paths(model, source);
    std::memcpy(source.sizes, known->bytes, sizeof(source.sizes));
    session = std::make_unique<Session>();
    auto &s = *session;
    s.id = want_id;
    if (!s.resources.Start(PlanFor(source), SceneResources::Shortage::Stop)) { status.failed = true; session.reset(); }
    else s.resources.Step(); // ヒープはこのフレームで作り、次のフレームから読む
    return false;
}
void Step() {
    const bool active = want && owner_ && FgobjDrawHook::Available();
    if (!StepShown(active)) StepPrefetch();
    if (active || session || prefetch_at < prefetch.size()) return;
    core::frame::Global().Remove(Step);
    registered = false;
}
bool Wire() { wired = true; return true; }
void Shutdown() {
    want = false; owner_ = nullptr; wired = false;
    StopPrefetch();
    if (session) {
        // 出すのをやめ、出した物を描き終わるまで待ってから返す。I/O は別の読み込み係が進める。
        if (!session->resources.Loading()) for (unsigned i = 0; i < TeardownFrames; ++i) session->native.Wait();
        if (!session->resources.Shutdown(core::limits::WorldShutdownPolls)) session.release(); // 読み込み中は残す
        else session.reset();
    }
    if (registered) core::frame::Global().Remove(Step);
    registered = false;
}
} // namespace

bool Show(const void *owner, std::uint16_t id, unsigned x, unsigned y) {
    if (!wired || !owner || (owner_ && owner_ != owner)) return false;
    owner_ = owner; want = true; want_id = id; want_x = x; want_y = y;
    return Register();
}
void Hide(const void *owner) {
    if (owner_ != owner) return;
    want = false; owner_ = nullptr;
}
void Prefetch(std::span<const std::uint16_t> ids) {
    if (!wired) return;
    prefetch.assign(ids.begin(), ids.end());
    prefetch_at = 0;
    if (sizes.capacity() < ids.size()) sizes.reserve(ids.size() < MaxSizes ? ids.size() : MaxSizes);
    if (!prefetch.empty()) Register();
}
void StopPrefetch() { prefetch.clear(); prefetch_at = 0; }
Status Get() { return status; }
void SetWave(std::uint8_t alpha, std::uint8_t wave, std::uint8_t speed) { alpha_ = alpha; wave_ = wave; speed_ = speed ? speed : 1; }
const core::Feature &Feature() {
    static const core::Feature f{"preview", Wire, Shutdown, core::ShutdownStage::DrawHooks};
    return f;
}
} // namespace gohan::world::Preview
