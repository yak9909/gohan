#include "game/player_clone_draw.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <cstddef>
#include <cstring>
#include <iterator>

extern "C" void gohan_late_draw_callback();

namespace gohan::game::player_clone::draw {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
using Context = GfxRenderContext;
static_assert(offsetof(Context, material) == 32 && offsetof(Context, camera) == 40 && offsetof(Context, light_state) == 64 &&
              offsetof(Context, fog) == 160 && offsetof(Context, unk_A4) == 164 && offsetof(Context, unk_B8) == 184 && offsetof(Context, state_keys) == 256);
static_assert(offsetof(GfxCamera, view) == 328 && offsetof(GfxCamera, projection) == 424);
static_assert(offsetof(Context, unk_1C) == 28 && offsetof(Context, prev_material) == 36);
constexpr std::uintptr_t SceneContexts = 0x009C3098, DrawContext = 0x0094CA48; // Scene ごとの描画の文脈の表と、描画の入れ物
constexpr unsigned LightSets = 144;                  // 光の状態の中: 光の組 4 本の表
constexpr unsigned NodeModelView = 444;              // 法線の向きに使う行列（3×4）
bool visible = false;
Parts parts;
clone_math::Pose pose;
clone_math::Light light;
unsigned alpha = 255;
clone_math::Lens lens;
alignas(8) GfxCamera camera;

bool Heap(std::uint32_t p) { return p >= 0x08000000u && p < 0x40000000u && !(p & 3u); } // ノードはプラグインの外のどのヒープにもある
std::uint32_t &Word(std::uintptr_t address) { return *reinterpret_cast<std::uint32_t *>(address); }
std::uint32_t Relative(std::uintptr_t at) { // 自分の位置からの差で書かれた番地
    const auto offset = Word(at);
    return offset ? std::uint32_t(at) + offset : 0;
}
std::uint32_t NodeOf(const void *holder) {
    const auto address = reinterpret_cast<std::uintptr_t>(holder);
    if (!address || (address & 3u)) return 0; // 体の入れ物はプラグインの中にあるので、ヒープの範囲では調べない
    const auto node = Word(address + 4);
    return Heap(node) ? node : 0;
}

// ---- 光 ----
// ゲームの光は、向きがゲームのカメラに合わせてあり、屋外では 1 つも無い事もある。自前の組に差し替える。
// 読まれる欄だけを埋めた光 3 つ。ゲームの光があれば写してから、色と向きを替える。
struct Lights {
    static constexpr unsigned Object = 0x190 / 4, Resource = 0x120 / 4;
    static constexpr unsigned Ambient = 12, Hemisphere = 16, Fragments = 68, FragmentsEnd = 72; // 組の中
    static constexpr unsigned ResourceAt = 8, LinkAt = 12, DirectionAt = 380;                   // 光の中
    static constexpr unsigned Flags = 24, Enabled = 180, Kind = 184, FragmentColors = 0xFC, AmbientColor = 200, Ground = 184, Sky = 200; // 資源の中
    static constexpr std::uint32_t Grey(unsigned v) { return 0xFF000000u | v << 16 | v << 8 | v; }
    std::uint32_t object[3][Object]{}, resource[3][Resource]{};
    std::uint32_t set[0x60 / 4]{}, fragments[1]{}, sets[4]{};

    static std::uint32_t Address(const void *p) { return std::uint32_t(reinterpret_cast<std::uintptr_t>(p)); }
    std::uint32_t &InResource(unsigned i, unsigned offset) { return resource[i][offset / 4]; }
    // i = 0 環境光、1 半球、2 方向光。
    void Make(unsigned i, std::uint32_t original, unsigned object_bytes, unsigned resource_bytes, std::uintptr_t vtable) {
        std::memset(object[i], 0, sizeof(object[i]));
        std::memset(resource[i], 0, sizeof(resource[i]));
        if (original) {
            std::memcpy(object[i], reinterpret_cast<const void *>(std::uintptr_t(original)), object_bytes);
            std::memcpy(resource[i], reinterpret_cast<const void *>(std::uintptr_t(Word(original + ResourceAt))), resource_bytes);
        } else {
            object[i][0] = std::uint32_t(vtable);
            InResource(i, Flags) = 1;
            reinterpret_cast<std::uint8_t *>(resource[i])[Enabled] = 1;
        }
        object[i][ResourceAt / 4] = Address(resource[i]);
    }
    void Build(std::uintptr_t game_sets, const GfxCamera &game_camera) {
        std::uint32_t original[3]{};
        const auto usable = [](std::uint32_t light) { return Heap(light) && Heap(Word(light + ResourceAt)); };
        if (Heap(std::uint32_t(game_sets)))
            for (unsigned k = 0; k < 4; ++k) {
                const auto one = Word(game_sets + 4 * k);
                if (!Heap(one)) continue;
                if (!original[0] && usable(Word(one + Ambient))) original[0] = Word(one + Ambient);
                if (!original[1] && usable(Word(one + Hemisphere))) original[1] = Word(one + Hemisphere);
                const auto first = Word(one + Fragments);
                if (!original[2] && Heap(first) && Word(one + FragmentsEnd) > first && usable(Word(first))) original[2] = Word(first);
            }
        Make(0, original[0], 0x20, 0xD0, nw_gfx_AmbientLight_vtable);
        Make(1, original[1], 0x20, 0xF0, nw_gfx_HemiSphereLight_vtable);
        Make(2, original[2], 0x190, 0x110, nw_gfx_FragmentLight_vtable);
        InResource(0, AmbientColor) = Grey(light.Level(light.ambient));
        const float sky = float(light.Level(light.sky)) / 255.0f, even[4] = {sky, sky, sky, 1.0f}; // 空と地面を同じにして、向きの影響を無くす
        std::memcpy(&InResource(1, Ground), even, sizeof(even));
        std::memcpy(&InResource(1, Sky), even, sizeof(even));
        object[1][LinkAt / 4] = 0;
        InResource(2, Kind) = 0; // 方向光
        const std::uint32_t colors[4] = {Grey(light.Level(light.light_ambient)), Grey(light.Level(light.diffuse)),
                                         Grey(light.Level(light.specular)), Grey(light.Level(light.specular))}; // 環境・拡散・照り返し 2 つ
        std::memcpy(&InResource(2, FragmentColors), colors, sizeof(colors));
        float direction[3];
        clone_math::LightDirection(game_camera.view, float(light.x), float(light.y), float(light.z), direction);
        std::memcpy(&object[2][DirectionAt / 4], direction, sizeof(direction));
        std::memset(set, 0, sizeof(set));
        set[Ambient / 4] = Address(object[0]);
        set[Hemisphere / 4] = Address(object[1]);
        fragments[0] = Address(object[2]);
        set[Fragments / 4] = Address(fragments);
        set[FragmentsEnd / 4] = Address(fragments + 1);
        for (auto &one : sets) one = Address(set);
    }
} lights;

// 光の状態を初めに戻し、次の材質で送り直させる。一緒に消える 3 つの欄は元へ戻す。
void ResetLights(Context &ctx) {
    auto *const fog = ctx.fog;
    auto *const active = ctx.unk_A4; // 光の向きを直すのに使うカメラ
    const auto tail = ctx.unk_B8;
    CALL(LightState_Reset)(ctx.light_state);
    ctx.fog = fog;
    ctx.unk_A4 = active;
    ctx.unk_B8 = tail;
}
void ForgetNode(Context &ctx) { ctx.unk_1C = 0; } // 前に送ったノード。0 にすると送り直す
void ForgetMaterial(Context &ctx) { ctx.prev_material = nullptr; }

// 描く間だけ光・法線の行列・カメラを差し替える。作った所で替え、壊れる所で必ず戻す。
class Swap {
  public:
    Swap(Context &ctx, GfxCamera &scene_camera) : ctx_(ctx), scene_camera_(scene_camera) {
        auto &game_camera = *static_cast<GfxCamera *>(ctx.unk_A4);
        auto &sets = Word(reinterpret_cast<std::uintptr_t>(ctx.light_state) + LightSets);
        saved_sets_ = sets;
        lights.Build(sets, game_camera);
        sets = Lights::Address(lights.sets);
        ResetLights(ctx);
        // ノードの行列はゲームのカメラで計算してある。専用のカメラの物へ直す。
        float inverse[3][4], to_own[3][4];
        clone_math::Invert(game_camera.view, inverse);
        clone_math::Multiply(camera.view, inverse, to_own);
        for (unsigned i = 0; i < parts.count; ++i) {
            node_[i] = NodeOf(parts.holder[i]);
            if (!node_[i]) continue;
            auto &matrix = *reinterpret_cast<float (*)[3][4]>(node_[i] + NodeModelView);
            std::memcpy(saved_[i], matrix, sizeof(matrix));
            clone_math::Multiply(to_own, saved_[i], matrix);
        }
        CALL(gfx_RenderContext_BindCamera)(&ctx, &camera, 1);
        ForgetMaterial(ctx);
        ForgetNode(ctx);
    }
    Swap(const Swap &) = delete;
    Swap &operator=(const Swap &) = delete;
    ~Swap() {
        for (unsigned i = parts.count; i--;) if (node_[i]) std::memcpy(reinterpret_cast<void *>(node_[i] + NodeModelView), saved_[i], sizeof(saved_[i]));
        ForgetNode(ctx_);
        ForgetMaterial(ctx_); // 半透明の合成を、次に描く物へ残さない
        for (auto &key : ctx_.state_keys) key = 0;
        Word(reinterpret_cast<std::uintptr_t>(ctx_.light_state) + LightSets) = saved_sets_;
        ResetLights(ctx_);
        CALL(gfx_RenderContext_BindCamera)(&ctx_, &scene_camera_, 1);
    }
    std::uintptr_t Node(unsigned i) const { return node_[i]; }
  private:
    Context &ctx_;
    GfxCamera &scene_camera_;
    std::uint32_t saved_sets_ = 0;
    std::uintptr_t node_[Parts::Max]{};
    float saved_[Parts::Max][3][4];
};

// ゲームのメッシュの描画と同じ手順で、材質と形の間に、薄く混ぜる指示を挟む。
void DrawFaded(void *draw_context, std::uintptr_t mesh, std::uintptr_t node) {
    const auto shapes = Relative(Word(node + 8) + 0xC8);
    const auto shape = Relative(shapes + 4 * Word(mesh + 0x18));
    auto &ctx = *reinterpret_cast<Context *>(std::uintptr_t(Word(reinterpret_cast<std::uintptr_t>(draw_context) + 8)));
    ctx.material = reinterpret_cast<void *>(std::uintptr_t(Word(Word(node + 0x164) + 4 * Word(mesh + 0x1C))));
    CALL(gfx_RenderContext_BindMaterial)(int(reinterpret_cast<std::uintptr_t>(&ctx)), 0);
    CALL(gfx_BindShape)(&ctx, reinterpret_cast<void *>(mesh));
    constexpr unsigned SourceConstant = 12, DestinationRest = 13; // 定数の不透明度と、その残り
    const std::uint32_t commands[] = {
        1, 0x000F0111, 1, 0x000F0110, // 描いた分を確定させる
        15, 0x803F0112, Word(g_GfxColorWriteAccess_addr), Word(g_GfxDepthReadAccess_addr), Word(g_GfxDepthWriteAccess_addr), 0, // 今の色も読む
        0x00E40100, 0x803F0100, SourceConstant << 16 | DestinationRest << 20 | 1u << 24 | std::uint32_t(DestinationRest) << 28, 3, std::uint32_t(alpha) << 24, 0,
    };
    auto &end = Word(g_GpuCmdPtr_addr);
    std::memcpy(reinterpret_cast<void *>(std::uintptr_t(end)), commands, sizeof(commands));
    end += sizeof(commands);
    CALL(gfx_DrawShapePrimitives)(int(reinterpret_cast<std::uintptr_t>(draw_context)), reinterpret_cast<int *>(node), reinterpret_cast<int *>(std::uintptr_t(shape)),
                                  int(Word(mesh + 0x28)));
    const unsigned bytes = Word(mesh + 0x6C);
    CALL(Mem_CopyBytes)(reinterpret_cast<void *>(std::uintptr_t(end)), reinterpret_cast<const void *>(std::uintptr_t(Word(mesh + 0x68))), bytes);
    end += bytes & ~3u;
}
// ノードの、層 layer のメッシュを描く（見えるかの判定はゲームの描画と同じ）。
void DrawLayer(std::uintptr_t node, unsigned layer, void *draw_context) {
    if (!node) return;
    const std::uintptr_t resource = Word(node + 8);
    std::uintptr_t mesh_at = Word(node + 0x170), mesh_end = Word(node + 0x174);
    if (mesh_at == mesh_end) { // 差し替えが無ければ資源の物
        mesh_at = Relative(resource + 184);
        mesh_end = mesh_at + 4 * Word(resource + 180);
    }
    const std::uintptr_t visible_at = Word(node + 0x17C);
    const bool own_visibility = visible_at != Word(node + 0x180);
    for (; mesh_at && mesh_at < mesh_end; mesh_at += 4) {
        const std::uintptr_t mesh = Relative(mesh_at);
        if (!mesh || !*reinterpret_cast<const std::uint8_t *>(mesh + 36)) continue;
        if (const int group = *reinterpret_cast<const std::int16_t *>(mesh + 38); group >= 0) {
            std::uintptr_t entry = visible_at + 8 * unsigned(group);
            if (!own_visibility) {
                const std::uintptr_t table = Relative(resource + 208);
                entry = table ? Relative(table + 16 * unsigned(group) + 40) : 0;
            }
            if (!entry || !*reinterpret_cast<const std::uint8_t *>(entry + 4)) continue;
        }
        const std::uintptr_t material = Word(Word(node + 0x164) + 4 * Word(mesh + 28));
        if (!Heap(std::uint32_t(material)) || (Word(Word(material + 8) + 32) & 0xFFu) != layer) continue;
        if (alpha < 255) DrawFaded(draw_context, mesh, node);
        else reinterpret_cast<void (*)(void *, std::uintptr_t, std::uintptr_t)>(gfx_DrawMesh_addr)(draw_context, mesh, node);
    }
}
void Draw(std::uint32_t scene_context) {
    if (!visible) return;
    // 世界（Scene 0）か、メニューの 3D（Scene 1）の、今のカメラで描き終えた所だけ。
    const auto *scenes = reinterpret_cast<const std::uint32_t *>(SceneContexts);
    const unsigned active = *reinterpret_cast<const std::uint8_t *>(g_RenderActiveScene_addr);
    if (active > 1 || scene_context != scenes[active]) return;
    const auto draw_context = Word(DrawContext);
    if (!Heap(draw_context)) return;
    const auto address = Word(draw_context + 8);
    if (!Heap(address) || address != Word(g_RenderContext_addr)) return;
    auto &ctx = *reinterpret_cast<Context *>(std::uintptr_t(address));
    auto *scene_camera = ctx.camera;
    if (!Heap(Lights::Address(scene_camera)) || scene_camera != *reinterpret_cast<g_CurrentSceneCamera_t *>(g_CurrentSceneCamera_addr)) return;
    if (active == 0) lens.Read(scene_camera->projection);
    if (!alpha || !lens.Valid() || !Heap(Lights::Address(ctx.unk_A4))) return;
    clone_math::View(camera.view);
    clone_math::Projection(lens, pose, camera.projection);
    const Swap swap(ctx, *scene_camera);
    for (unsigned layer = 0; layer < 4; ++layer)
        for (unsigned i = 0; i < parts.count; ++i) DrawLayer(swap.Node(i), layer, reinterpret_cast<void *>(std::uintptr_t(draw_context)));
}
const HookSpec hooks[] = {{{LateDraw_addr, LateDraw_len, LateDraw_crc32}, reinterpret_cast<std::uintptr_t>(&gohan_late_draw_callback), HookKind::Hook}};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

extern "C" void gohan_dispatch_late_draw(std::uint32_t scene_context) { Draw(scene_context); }

Result Wire() { return batch.Wire(); }
void Publish(const Parts &value, const clone_math::Pose &at, const clone_math::Light &lit, unsigned opacity) {
    parts = value;
    pose = at;
    light = lit;
    alpha = opacity > 255 ? 255 : opacity;
    visible = true;
}
void Clear() { visible = false; }
bool LensReady() { return lens.Valid(); }
void Shutdown() {
    visible = false;
    batch.Shutdown();
}
#undef CALL
} // namespace gohan::game::player_clone::draw
