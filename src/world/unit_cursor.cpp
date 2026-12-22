#include "world/unit_cursor.hpp"
#include "world/scene_resources.hpp"
#include "world/instanced_draw.hpp"
#include "world/material_tint.hpp"
#include "world/fgobj_draw_hook.hpp"
#include "world/frame_order.hpp"
#include "game/scene_native.hpp"
#include "core/frame.hpp"
#include "core/sync.hpp"
#include <memory>
#include <vector>

namespace gohan::world {
namespace {
using Native = game::scene::Native;
constexpr unsigned RetryFrames = 15;
constexpr unsigned Dims = 3;                              // 薄さの種類
constexpr std::uint8_t DimAlpha[Dims] = {90, 120, 60};     // 薄さごとの濃さ
// 体: 0 = 普通、1〜3 = 薄い（薄さの種類ごと）、4 = 印。体ごとに材質が別なので、続けて描いても
// ゲームが材質の書き出しを省かない（同じ材質を続けて描くと前の書き出しのまま描かれる）。
constexpr unsigned MarkBody = 1 + Dims;
constexpr unsigned Bodies = MarkBody + 1;
static_assert(Bodies <= game::scene::MaxBodies);
struct Wanted {
    const void *owner = nullptr;
    bool shown = false, over_ground = false;
    std::vector<UnitCursor::Position> positions, marks;
    std::vector<std::uint8_t> dims;
    game::material::Colour colour;
    std::uint32_t mark_rgb = 0;
    std::uint8_t mark_alpha = 0;
    bool diagonal = true;
    float scale = 1;
};
struct Session {
    Native native;
    SceneResources resources{native};
    InstancedDraw drawer{native};
    MaterialTint tint, mark;
    const void *owner = nullptr;
    game::scene::Identity identity{};
    std::vector<game::instance::Matrix> matrices[1 + Dims], marks; // 普通 → 薄い 1 → 2 → 3
    game::material::Colour colour;
    std::uint32_t mark_rgb = 0;
    std::uint8_t mark_alpha = 0;
    bool diagonal = true;
    unsigned quiet = 0, drawn = 0, failed = 0, mark_failure = 0;
};
core::SpinMutex requests, execution;
UnitCursor::Ownership ownership;
Wanted wanted;
UnitCursor::Report report;
std::unique_ptr<Session> session;
bool wired = false, registered = false, stopping = false;
static_assert(sizeof(Wanted) + sizeof(UnitCursor::Ownership) + sizeof(UnitCursor::Report) +
    sizeof(session) + 2 * sizeof(core::SpinMutex) + 3 <= core::limits::WorldResidentBytes);
void Step();
bool Register() {
    if (registered) return true;
    const auto change = core::frame::Global().Add(Step, order::Resources);
    registered = change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged;
    return registered;
}
void Draw(std::uintptr_t ctx, void *data) {
    if (!execution.TryLock()) return;
    auto &s = *static_cast<Session *>(data);
    game::material::View view;
    // 印（単色の板）はカーソルより先に、印の体で。描く間だけ印の体の材質を単色にする。
    if (!s.marks.empty()) {
        if (!s.native.Use(MarkBody)) s.mark_failure = 107;
        else if (!s.native.Material(view)) s.mark_failure = 101;
        else if (!s.mark.PushMark(view, s.mark_rgb, s.mark_alpha)) s.mark_failure = 102;
        else {
            s.mark_failure = 0;
            s.drawer.Draw(ctx, s.marks);
            s.mark.Restore();
        }
    }
    // 普通 → 薄い 1 → 2 → 3（束 g は体 g。作れなかった薄い体の分は Step が普通の束へ入れる）。
    // 色を付けられない時も、カーソルは元の見た目で描く。薄く描けなければ普通の濃さで描く。
    s.drawn = 0;
    for (unsigned g = 0; g <= Dims; ++g) {
        if (s.matrices[g].empty() || !s.native.Use(g)) continue;
        const bool ok = s.native.Material(view);
        bool tinted = ok && s.tint.Push(view, s.colour, g ? DimAlpha[g - 1] : 0xFF);
        if (ok && !tinted && g) tinted = s.tint.Push(view, s.colour, 0xFF);
        s.drawn += s.drawer.Draw(ctx, s.matrices[g]);
        if (tinted) s.tint.Restore();
    }
    s.native.Use(0);
    execution.Unlock();
}
game::scene::Plan Plan(bool diagonal) {
    game::scene::Plan p;
    p.files = {{"Ftr/Chip/UnitCursor.bcres", 16256}};
    p.model = "UnitCursor"; p.resource_bytes = core::limits::WorldResourceBytes; p.bodies = Bodies;
    p.instance_bytes = core::limits::WorldInstanceBytes;
    p.reserve_bytes = core::limits::WorldParentReserveBytes; p.cursor_animations = true;
    p.cursor_diagonal = diagonal;
    return p;
}
void SaveReport() {
    core::LockGuard lock(requests);
    if (!session) { report.stage = 0; report.parent_bytes = 0; report.positions = 0; return; }
    report.stage = static_cast<unsigned>(session->resources.State());
    report.failure = static_cast<unsigned>(session->resources.Failure());
    report.load_polls = session->resources.LoadPolls();
    report.parent_bytes = session->resources.ParentBytes();
    report.positions = 0;
    for (const auto &m : session->matrices) report.positions += m.size();
    report.drawn = session->drawn;
    report.mark_failure = session->mark_failure;
}
void Step() {
    if (!execution.TryLock()) return;
    Wanted desired;
    if (!requests.TryLock()) { execution.Unlock(); return; }
    desired = wanted;
    const bool stop = stopping;
    requests.Unlock();
    if (stop) { execution.Unlock(); return; }
    if (!session && desired.shown && desired.owner && FgobjDrawHook::Available())
        session = std::make_unique<Session>();
    if (session) {
        auto &s = *session;
        const bool same_scene = !s.owner || s.identity == s.native.Current();
        const bool want = desired.shown && desired.owner && (!s.owner || s.owner == desired.owner) &&
            same_scene && (!s.owner || s.diagonal == desired.diagonal) && FgobjDrawHook::Available();
        if (!want) {
            FgobjDrawHook::Remove(&s);
            const auto stage = s.resources.State();
            const bool used = stage == SceneResources::Stage::Ready || stage == SceneResources::Stage::Find ||
                stage == SceneResources::Stage::Instance || stage == SceneResources::Stage::Setup;
            if (used && ++s.quiet < 4) { SaveReport(); execution.Unlock(); return; }
            s.resources.Cancel();
        } else s.quiet = 0;
        // 組み立てに失敗したら、黙って約 0.5 秒後に組み直す（片付けは失敗の時に済んでいる）。
        if (want && s.resources.State() == SceneResources::Stage::Failed) {
            if (++s.failed >= RetryFrames) { s.failed = 0; s.resources.Cancel(); }
        } else s.failed = 0;
        s.resources.Step();
        const auto stage = s.resources.State();
        if (want && stage == SceneResources::Stage::Off) {
            s.owner = desired.owner; s.identity = s.native.Current();
            s.diagonal = desired.diagonal;
            s.resources.Start(Plan(s.diagonal), SceneResources::Shortage::Retry);
        } else if (want && stage == SceneResources::Stage::Ready) {
            for (auto &m : s.matrices) m.clear();
            for (unsigned i = 0; i < desired.positions.size(); ++i) {
                unsigned g = i < desired.dims.size() && desired.dims[i] <= Dims ? desired.dims[i] : 0;
                if (!s.native.Has(g)) g = 0; // 薄い体が無ければ普通の体で描く
                game::instance::Matrix m;
                Native::PositionMatrix(desired.positions[i], m);
                for (const unsigned at : {0u, 1u, 2u, 4u, 5u, 6u, 8u, 9u, 10u}) m[at] *= desired.scale;
                s.matrices[g].push_back(m);
            }
            s.marks.resize(desired.marks.size());
            for (unsigned i = 0; i < desired.marks.size(); ++i) Native::PositionMatrix(desired.marks[i], s.marks[i]);
            if (s.marks.empty()) s.mark_failure = 0;
            s.mark_rgb = desired.mark_rgb; s.mark_alpha = desired.mark_alpha;
            s.colour = desired.colour;
            s.native.Animate();
            FgobjDrawHook::Add(&s, desired.over_ground ? FgobjDrawHook::Where::OverGround : FgobjDrawHook::Where::Before,
                Draw, &s);
        }
        SaveReport();
        if (stage == SceneResources::Stage::Off && !want) session.reset();
    }
    if (!session && !desired.shown) {
        const auto change = core::frame::Global().Remove(Step);
        if (change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged) {
            core::LockGuard lock(requests);
            // Remove と次の要求が競合したら、希望に合わせて登録を戻す。
            registered = false;
            if (wanted.shown) Register();
        }
    }
    execution.Unlock();
}
bool Wire() { core::LockGuard lock(requests); stopping = false; wired = true; return true; }
void Shutdown() {
    core::LockGuard run(execution);
    { core::LockGuard lock(requests); stopping = true; wired = false; wanted = {}; }
    if (session) {
        Native::Pause();
        FgobjDrawHook::Remove(session.get());
        Native::Resume();
        // 描いたコマンドが使い終わるまで4フレーム相当。I/O は別の読み込み係が進める。
        if (!session->resources.Loading()) for (unsigned i = 0; i < 4; ++i) session->native.Wait();
        const bool drained = session->resources.Shutdown(core::limits::WorldShutdownPolls);
        SaveReport();
        if (!drained) {
            core::LockGuard lock(requests);
            report.retained_on_shutdown = true;
            // holder、パス、allocator も含む Session 全体を残す。
            session.release();
        } else session.reset();
    }
    core::frame::Global().Remove(Step);
    registered = false;
}
}
bool UnitCursor::Acquire(const void *owner) {
    core::LockGuard lock(requests);
    if (!wired || stopping || !ownership.Acquire(owner)) return false;
    wanted.owner = owner; return true;
}
bool UnitCursor::Release(const void *owner) {
    core::LockGuard lock(requests);
    if (!ownership.Release(owner)) return false;
    wanted = {}; return true;
}
bool UnitCursor::Desired(const void *owner, bool shown, std::span<const Position> positions, game::material::Colour colour,
                         bool over_ground, std::span<const std::uint8_t> dims) {
    core::LockGuard lock(requests);
    if (!wired || stopping || !ownership.Is(owner) || positions.size() > core::limits::WorldPositions) return false;
    if (shown && !Register()) return false;
    wanted.owner = owner; wanted.shown = shown; wanted.colour = colour; wanted.over_ground = over_ground;
    wanted.positions.assign(positions.begin(), positions.end());
    wanted.dims.assign(dims.begin(), dims.end());
    if (!shown) wanted.marks.clear();
    return true;
}
bool UnitCursor::Shape(const void *owner, float scale, bool diagonal) {
    core::LockGuard lock(requests);
    if (!wired || stopping || !ownership.Is(owner) || !(scale > 0)) return false;
    wanted.scale = scale; wanted.diagonal = diagonal;
    return true;
}
bool UnitCursor::Marks(const void *owner, std::span<const Position> marks, std::uint32_t rgb, std::uint8_t alpha) {
    core::LockGuard lock(requests);
    if (!wired || stopping || !ownership.Is(owner) || marks.size() > core::limits::WorldPositions) return false;
    wanted.marks.assign(marks.begin(), marks.end());
    wanted.mark_rgb = rgb; wanted.mark_alpha = alpha;
    return true;
}
bool UnitCursor::Busy(const void *owner) { core::LockGuard lock(requests); return ownership.Get() && !ownership.Is(owner); }
UnitCursor::Report UnitCursor::Status() { core::LockGuard lock(requests); return report; }
const core::Feature &UnitCursor::Feature() {
    static const core::Feature f{"unit_cursor", Wire, Shutdown, core::ShutdownStage::DrawHooks}; return f;
}
}
