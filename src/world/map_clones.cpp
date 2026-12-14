#include "world/map_clones.hpp"
#include "core/frame.hpp"
#include "world/frame_order.hpp"
#include <algorithm>
#include <array>

namespace gohan::world::MapClones {
namespace {
namespace mc = game::map_clones;
const void *owner_ = nullptr;
bool registered = false, wired = false;
std::array<mc::Clone, mc::MaxClones> clones{};
unsigned count = 0;

void Step() {
    mc::Frame(std::span<const mc::Clone>(clones.data(), owner_ ? count : 0));
    // 出していない・片付けも済んだ: 抜ける。
    if (!owner_ && !mc::Active()) {
        core::frame::Global().Remove(Step);
        registered = false;
    }
}
bool Register() {
    if (registered) return true;
    const auto r = core::frame::Global().Add(Step, order::Clones).result;
    registered = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
    return registered;
}
bool Wire() { wired = true; return true; }
void Shutdown() {
    owner_ = nullptr; count = 0; wired = false;
    if (registered) core::frame::Global().Remove(Step);
    registered = false;
    mc::Abandon();
}
} // namespace

bool Show(const void *owner, std::span<const mc::Clone> want) {
    if (!wired || !owner || (owner_ && owner_ != owner)) return false;
    if (want.empty()) { Hide(owner); return true; }
    owner_ = owner;
    count = unsigned(std::min<std::size_t>(want.size(), mc::MaxClones));
    std::copy_n(want.begin(), count, clones.begin());
    return Register();
}
void Hide(const void *owner) {
    if (owner_ != owner) return;
    owner_ = nullptr;
    count = 0;
}
const core::Feature &Feature() {
    static const core::Feature f{"map clones", Wire, Shutdown, core::ShutdownStage::DrawHooks};
    return f;
}
} // namespace gohan::world::MapClones
