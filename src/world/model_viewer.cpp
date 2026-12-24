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
constexpr unsigned TeardownFrames = 4; // 出すのをやめてから返すまで（描いている途中の参照を残さない）
struct Session {
    Native native;
    SceneResources resources{native};
    Model model;
    game::scene::Identity place;
    unsigned quiet = 0;
};
std::unique_ptr<Session> session;
Model wanted;
Pose pose;
bool shown = false, wired = false, registered = false;
Status status;
Lost lost = Lost::None;
void Lose(Lost why) { if (shown) lost = why; shown = false; }

void Step() {
    if (session) {
        auto &s = *session;
        if (!(s.place == s.native.Current())) Lose(Lost::Room); // 部屋が変わったら消す。出し直すまで作らない
        if (!shown || !(s.model == wanted) || s.quiet) {
            // 読み込みの途中なら終わるまで進める。後は、資源の段を進めずに（進めると部屋が変わった時にその場で返す）待ってから返す。
            if (s.resources.Loading()) s.resources.Step();
            else if (++s.quiet > TeardownFrames) {
                s.resources.Cancel();
                session.reset();
            }
            return;
        }
        s.resources.Step();
        const auto stage = s.resources.State();
        status.stage = unsigned(stage);
        status.failure = unsigned(s.resources.Failure());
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
    const auto place = Native{}.Current();
    if (!place.owner) return;
    game::scene::Plan plan;
    plan.files = {{wanted.path, wanted.bytes}};
    plan.model_index = int(wanted.index);
    plan.kind = game::scene::ModelKind::ModelOrSkeletal;
    plan.resource_bytes = wanted.bytes * 2 + 0x4000;
    plan.instance_bytes = InstanceBytes;
    plan.reserve_bytes = ParentReserve;
    session = std::make_unique<Session>();
    session->model = wanted;
    session->place = place;
    status = {};
    if (!session->resources.Start(std::move(plan), SceneResources::Shortage::Stop)) { session.reset(); Lose(Lost::Failed); }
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
    if (!registered) Lose(Lost::Failed);
}
void Hide() { shown = false; }
bool Shown() { return shown; }
Lost WhyLost() { return lost; }
void SetPose(const Pose &value) { pose = value; }
Status Get() { return status; }
const core::Feature &Feature() {
    static const core::Feature f{"model_viewer", Wire, Shutdown, core::ShutdownStage::DrawHooks};
    return f;
}
} // namespace gohan::world::ModelViewer
