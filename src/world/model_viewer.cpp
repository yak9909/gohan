#include "world/model_viewer.hpp"
#include "core/frame.hpp"
#include "game/player.hpp"
#include "game/scene_native.hpp"
#include "world/frame_order.hpp"
#include "world/scene_resources.hpp"
#include <memory>

namespace gohan::world::ModelViewer {
namespace {
using Native = game::scene::Native;
using Stage = SceneResources::Stage;
// 実体の大きさは骨と材質の数で変わる。ゲームの生成は確保の失敗を確かめないので、多めに取る。
constexpr std::uint32_t InstanceBytes = 0x10000, ParentReserve = 0xC000;
constexpr unsigned TeardownFrames = 2;
struct Session {
    Native native;
    SceneResources resources{native};
    Model model;
    unsigned quiet = 0;
};
std::unique_ptr<Session> session;
Model wanted;
Pose pose;
bool shown = false, wired = false, registered = false;
Status status;

void Step() {
    if (session) {
        auto &s = *session;
        s.resources.Step();
        const auto stage = s.resources.State();
        status.stage = unsigned(stage);
        status.failure = unsigned(s.resources.Failure());
        if (!shown || !(s.model == wanted)) {
            // 出すのをやめ、描き終わるのを待ってから返す。
            if (!s.resources.Loading() && ++s.quiet >= TeardownFrames) {
                s.resources.Cancel();
                session.reset();
            }
            return;
        }
        // 部屋が変わると資源を手放して Off になる。出し直すまで作らない。
        if (stage == Stage::Off) { session.reset(); shown = false; return; }
        if (stage != Stage::Ready) return;
        status.models = s.native.ModelCount();
        status.name = s.native.ModelName();
        std::array<float, 3> at;
        if (!game::player::Position(at)) return;
        for (unsigned i = 0; i < 3; ++i) at[i] += pose.offset[i];
        game::instance::Matrix m;
        Native::PositionMatrix(at, m);
        for (unsigned row = 0; row < 3; ++row) for (unsigned column = 0; column < 3; ++column) m[row * 4 + column] *= pose.scale;
        s.native.Submit(m);
        return;
    }
    if (!shown) {
        core::frame::Global().Remove(Step);
        registered = false;
        status = {};
        return;
    }
    if (!Native{}.Current().owner) return;
    game::scene::Plan plan;
    plan.files = {{wanted.path, wanted.bytes}};
    plan.model_index = int(wanted.index);
    plan.kind = game::scene::ModelKind::ModelOrSkeletal;
    plan.resource_bytes = wanted.bytes * 2 + 0x4000;
    plan.instance_bytes = InstanceBytes;
    plan.reserve_bytes = ParentReserve;
    session = std::make_unique<Session>();
    session->model = wanted;
    status = {};
    if (!session->resources.Start(std::move(plan), SceneResources::Shortage::Stop)) { session.reset(); shown = false; }
}
bool Wire() { return wired = true; }
void Shutdown() {
    shown = wired = false;
    if (session) {
        if (!session->resources.Loading()) for (unsigned i = 0; i < TeardownFrames; ++i) session->native.Wait();
        // 読み込みが終わらない時は、読み込み先を残す。
        if (session->resources.Shutdown(core::limits::WorldShutdownPolls)) session.reset();
        else session.release();
    }
    if (registered) core::frame::Global().Remove(Step);
    registered = false;
}
} // namespace
void Show(const Model &model) {
    if (!wired || model.path.empty() || !model.bytes || model.bytes > 16u * 1024 * 1024) return;
    wanted = model;
    shown = true;
    if (registered) return;
    const auto r = core::frame::Global().Add(Step, order::Preview).result;
    registered = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
    if (!registered) shown = false;
}
void Hide() { shown = false; }
bool Shown() { return shown; }
void SetPose(const Pose &value) { pose = value; }
Status Get() { return status; }
const core::Feature &Feature() {
    static const core::Feature f{"model_viewer", Wire, Shutdown, core::ShutdownStage::DrawHooks};
    return f;
}
} // namespace gohan::world::ModelViewer
