#include "game/lyt/top_overlay.hpp"
#include "game/hook_batch.hpp"
#include "game/lyt/resource_api.hpp"
#include "game/map_collapse.hpp"
#include <CTRPluginFramework.hpp>

namespace gohan::game::lyt {
namespace {
using Address = std::uintptr_t;
constexpr Address DrawMenu3d = 0x004EA01C; // 上画面のメニューの 3D。無い時も、目ごとに必ず呼ばれる
constexpr Address SetViewport = 0x005692DC, ReplayList = 0x00566E30, RecordList = 0x00566EA0;
constexpr CodeCheck Checks[] = {{SetViewport, 32, 0x228BDA98}, {ReplayList, 32, 0x4875EBD3}, {RecordList, 32, 0x7C448A1A}};
struct GameCalls {
    static void miniMap(int display) { map_collapse::DrawMiniMap(display); }
    static void record(generated::SsysMaLayoutList *l) { reinterpret_cast<void (*)(generated::SsysMaLayoutList *)>(RecordList)(l); }
    static void viewport(generated::SsysMaLayoutMgr *m, int width, int height) { reinterpret_cast<void (*)(generated::SsysMaLayoutMgr *, int, int)>(SetViewport)(m, width, height); }
    static void replay(generated::SsysMaLayoutList *l, int display) { reinterpret_cast<void (*)(generated::SsysMaLayoutList *, int)>(ReplayList)(l, display); }
};
alignas(8) generated::SsysMaLayoutList list{};
bool wired = false;

int Draw(int display) {
    const int result = CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<int>(display);
    detail::DrawTopLayers<GameCalls>(list, detail::GameResourceApi().manager(), display);
    return result;
}
const HookSpec hooks[] = {{{DrawMenu3d, 32, 0x29573AF4}, reinterpret_cast<Address>(&Draw), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);

bool Wire() {
    wired = VerifyNative(Checks) && batch.Wire() == Result::Ok;
    return true; // 使えなくても、メニューは 2D の一覧で出る
}
void Shutdown() {
    batch.Shutdown();
    wired = false;
}
const core::Feature feature{"game.top_overlay", Wire, Shutdown, core::ShutdownStage::GameHooks};
} // namespace
generated::SsysMaLayoutList *TopOverlay() { return wired ? &list : nullptr; }
const core::Feature &TopOverlayFeature() { return feature; }
} // namespace gohan::game::lyt
