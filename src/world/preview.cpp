#include "world/preview.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "game/building_preview.hpp"
#include "game/scene_native.hpp"
#include "world/fgobj_draw_hook.hpp"
#include "world/frame_order.hpp"
#include "world/instanced_draw.hpp"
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
constexpr unsigned MaxSources = 64, TeardownFrames = 2;

struct Session {
    Native native;
    SceneResources resources{native};
    InstancedDraw drawer{native};
    std::uint16_t id = 0;
    unsigned x = 0, y = 0, quiet = 0;
    bool translucent = false;
    pv::Translucent tint;
    game::instance::Matrix matrix{};
};
struct Job { std::uint16_t id; pv::Source source; };

const void *owner_ = nullptr;
bool want = false, registered = false, wired = false, resolving = false;
std::uint16_t want_id = 0;
unsigned want_x = 0, want_y = 0;
std::vector<std::pair<std::uint16_t, pv::Source>> sources; // 引いた大きさの記憶（村の外へ出ても残す）
std::unique_ptr<Session> session;
std::uint8_t alpha_ = 0xA0, wave_ = 0x40, speed_ = 11;
unsigned phase = 0;
Status status;

const pv::Source *Find(std::uint16_t id) {
    for (const auto &s : sources) if (s.first == id) return &s.second;
    return nullptr;
}
void Remember(std::uint16_t id, const pv::Source &s) {
    if (Find(id)) return;
    if (sources.size() >= MaxSources) sources.erase(sources.begin());
    sources.emplace_back(id, s);
}
void Resolve(std::uint16_t id) {
    if (resolving) return;
    auto *job = new (std::nothrow) Job{id, {}};
    if (!job) return;
    char model[48];
    if (!pv::ModelName(id, model)) { Remember(id, {}); delete job; return; } // fobj_ / sobj_ でない
    pv::Paths(model, job->source);
    resolving = core::jobs::Submit({job, [](void *p) { pv::ResolveSizes(static_cast<Job *>(p)->source); },
        [](void *p) { auto *j = static_cast<Job *>(p); Remember(j->id, j->source); resolving = false; delete j; },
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
void Draw(std::uintptr_t ctx, void *data) {
    auto &s = *static_cast<Session *>(data);
    s.drawer.Draw(ctx, std::span<const game::instance::Matrix>(&s.matrix, 1));
}
void Step();
bool Register() {
    if (registered) return true;
    const auto r = core::frame::Global().Add(Step, order::Preview).result;
    registered = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
    return registered;
}
void Step() {
    const bool active = want && owner_ && FgobjDrawHook::Available();
    if (session) {
        auto &s = *session;
        // 読み込みの途中は切れ目まで進める。種類が変わった・止める時は、描くのをやめて数フレーム後に返す。
        if (!active || s.id != want_id) {
            FgobjDrawHook::Remove(&s);
            if (!s.resources.Loading() && ++s.quiet >= TeardownFrames) s.resources.Cancel();
            s.resources.Step();
            if (s.resources.State() == SceneResources::Stage::Off ||
                s.resources.State() == SceneResources::Stage::Failed) session.reset();
            return;
        }
        s.quiet = 0;
        s.resources.Step();
        const auto stage = s.resources.State();
        status.id = s.id;
        status.failed = stage == SceneResources::Stage::Failed;
        status.failure = unsigned(s.resources.Failure());
        status.ready = stage == SceneResources::Stage::Ready;
        if (!status.ready) return;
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
        FgobjDrawHook::Add(&s, FgobjDrawHook::Where::Before, Draw, &s);
        return;
    }
    if (!active) {
        core::frame::Global().Remove(Step);
        registered = false;
        return;
    }
    const auto *src = Find(want_id);
    if (!src) { status = {}; status.id = want_id; Resolve(want_id); return; }
    if (!src->ok) { status = {}; status.id = want_id; status.unavailable = true; return; }
    session = std::make_unique<Session>();
    auto &s = *session;
    s.id = want_id;
    status = {}; status.id = want_id;
    if (!s.resources.Start(PlanFor(*src), SceneResources::Shortage::Stop)) { status.failed = true; session.reset(); }
}
bool Wire() { wired = true; return true; }
void Shutdown() {
    want = false; owner_ = nullptr; wired = false;
    if (session) {
        Native::Pause();
        FgobjDrawHook::Remove(session.get());
        Native::Resume();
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
Status Get() { return status; }
void SetWave(std::uint8_t alpha, std::uint8_t wave, std::uint8_t speed) { alpha_ = alpha; wave_ = wave; speed_ = speed ? speed : 1; }
const core::Feature &Feature() {
    static const core::Feature f{"preview", Wire, Shutdown, core::ShutdownStage::DrawHooks};
    return f;
}
} // namespace gohan::world::Preview
