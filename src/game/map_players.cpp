#include "game/map_players.hpp"
#include "game/map_players_rules.hpp"
#include "game/map_collapse.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include "core/signal.hpp"
#include <array>
#include <cstring>

namespace gohan::game::map_players {
namespace {
using namespace generated;
using Address = std::uintptr_t;
constexpr Address SlotPacket = 0x005C2714, DrawerTable = 0x008FBF04, BeginReplay = 0x004B8C34;
constexpr unsigned OwnLayout = 44132 + 264, OwnPane = 44132 + 784, OtherPane = 44920 + 784, OwnIndex = 0x13268, PeerMask = 0x1326C;
constexpr unsigned DrawerEnd = 0x004D7238;
const CodeCheck checks[] = {
    {SlotPacket, 16, 0x11F5E87C}, {Net_IsMultiplayer_addr, 16, 0xC8798397}, {Room_GetCurrentId_addr, 16, 0xC4627A1F},
    {vc_A_GETONLINEPLAYERINDEX_addr, 16, 0x49F82929}, {vc_PLAYERINSTANCE_addr, 16, 0xEB5390C5},
    {0x0022166C, 16, 0xD93FE45E}, {DrawerTable, 28, 0x506BD7E2}, {BeginReplay, 16, 0x0CE2C343},
    {DrawerEnd, 16, 0xFBAC87F4}, {0x004D7274, 16, 0x7D77AA25}, {0x004D71D4, 16, 0xF33F40A6},
    {0x00133A64, 16, 0x3F70277E}, {nwlyt_Picture_DrawToCommandList_addr, 16, 0xBCB4FC9D}
};
core::Signal ready, enabled;
template<class T> T At(Address addr) { T v; std::memcpy(&v, reinterpret_cast<const void *>(addr), sizeof(v)); return v; }
bool Read(Address a, std::size_t n) { return a && memory::Readable(a, n); }
bool PaneOk(const NwLytPane *p) { return Read(reinterpret_cast<Address>(p), sizeof(*p)); }
// 純正の本人の印は1枚の Picture。木を借用し、別の種類や壊れた循環には手を出さない。
bool FindPicture(NwLytPane *pane, NwLytPicture *&out, unsigned &budget, unsigned depth, bool visible_only = true) {
    if (!PaneOk(pane) || !budget || depth >= 6) return false;
    --budget;
    if (visible_only && (!(pane->flags & 1u) || !pane->global_alpha)) return true;
    if (reinterpret_cast<Address>(pane->vptr) == vtbl_nw_lyt_Picture_addr) {
        auto *p = reinterpret_cast<NwLytPicture *>(pane);
        if (out || !Read(reinterpret_cast<Address>(p), sizeof(*p))) return false;
        out = p;
    }
    auto *sentinel = &pane->children;
    for (auto *link = sentinel->next; link != sentinel;) {
        if (!budget || !Read(reinterpret_cast<Address>(link), sizeof(*link))) return false;
        auto *child = reinterpret_cast<NwLytPane *>(reinterpret_cast<Address>(link) - offsetof(NwLytPane, sibling_link));
        if (!PaneOk(child) || child->parent != pane || !FindPicture(child, out, budget, depth + 1, visible_only)) return false;
        link = link->next;
    }
    return true;
}
// 描画する時点の通信状態と位置だけを読み、どの相手のポインタも次のフレームへ保持しない。
unsigned ReadPeers(const View &view, Point self, float width, float height, std::array<Point, 4> &marks) {
    if (!reinterpret_cast<int (*)()>(Net_IsMultiplayer_addr)()) return 0;
    auto net = At<Address>(g_NetGameMgrPtr_addr);
    if (!memory::IsHeapPointer(net) || !Read(net, PeerMask + 1)) return 0;
    const unsigned own = player::LocalIndex();
    if (own >= 4 || !player::LocalActor() || At<std::uint8_t>(net + OwnIndex) != own) return 0;
    auto &fields = switch_watch::Fields;
    if (At<std::uint8_t>(fields[switch_watch::NextRoom].address) < 0xA5 ||
        At<std::uint16_t>(fields[switch_watch::Requested].address) != 0xFFFF || !At<Address>(fields[switch_watch::Scene].address)) return 0;
    const unsigned room = reinterpret_cast<Room_GetCurrentId_t>(Room_GetCurrentId_addr)();
    const auto mask = At<std::uint8_t>(net + PeerMask);
    unsigned drawn = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (i == own || !(mask & (1u << i))) continue;
        const auto packet = reinterpret_cast<Address>(reinterpret_cast<const void *(*)(unsigned)>(SlotPacket)(i));
        if (!Read(packet, 1)) continue;
        const auto actor = reinterpret_cast<Address>(reinterpret_cast<void *(*)(unsigned, unsigned)>(vc_PLAYERINSTANCE_addr)(i, 1));
        if (!Read(actor, 429) || !memory::IsClass(actor, "8AcPlayer")) continue;
        auto flags = At<std::uint8_t>(actor + 102);
        const PeerState peer{own, i, mask, room, At<std::uint8_t>(packet), At<std::uint8_t>(actor + 428),
            At<std::uint8_t>(actor + 425), !(At<std::uint8_t>(actor + 369) & 0x20u), bool((flags & 2u) && !(flags & 0x20u))};
        if (!Eligible(peer)) continue;
        Point mark;
        if (Project(view, At<float>(actor + 20), At<float>(actor + 28), mark) && !OverlapsOwn(mark, self, width, height)) {
            marks[i] = {mark.x - self.x, mark.y - self.y};
            drawn |= 1u << i;
        }
    }
    // 画面の入れ替えや切断を同じ描画処理の最後にも確認する。
    if (net != At<Address>(g_NetGameMgrPtr_addr) || own != player::LocalIndex() ||
        room != static_cast<unsigned>(reinterpret_cast<Room_GetCurrentId_t>(Room_GetCurrentId_addr)())) return 0;
    return drawn & At<std::uint8_t>(net + PeerMask);
}
// 同じアトラスを参照する種類0の純正Pictureか、材質の1枚の画像と大きさで照合する。
bool AtlasPicture(NwLytPicture *p) {
    if (!p || !Read(reinterpret_cast<Address>(p->material), sizeof(*p->material))) return false;
    const auto *m = p->material;
    if ((m->capacity_bits & 0x3Fu) != 0x15u || (m->count_bits & 0x3Fu) != 0x15u ||
        !Read(reinterpret_cast<Address>(m->variable_data), sizeof(NwLytTexMap))) return false;
    const auto &t = m->variable_data[0];
    return t.texture_address && t.image_width == 64 && t.image_height == 64 && t.texture_width == 64 && t.texture_height == 64;
}
View ReadView(Address part) {
    const float *r = reinterpret_cast<const float *>(part + 45972), *s = reinterpret_cast<const float *>(part + 46036);
    return {s[0], s[1], s[2], s[3], s[4], s[5], r[0], r[1], r[2], r[3], At<std::uint8_t>(part + 45988) == 1};
}
void DrawMarks(const SsysMaLayoutNode &node, const NwLytPicture &source, const float (&parent)[3][4],
               const std::array<Point, 4> &marks, unsigned visible) {
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i) if (visible & (1u << i)) ++count;
    if (!count || !enabled.Get()) return;
    // 座標の用意がまだ終わっていないゲームの部品には描かない。
    for (unsigned i = 0; i < 3; ++i) for (unsigned j = 0; j < 4; ++j)
        if (!std::isfinite(source.pane.global_mtx[i][j]) || !std::isfinite(parent[i][j])) return;
    auto *manager = At<SsysMaLayoutMgr *>(g_LayoutMgr_addr);
    auto *drawer = manager ? &manager->drawer : nullptr;
    auto d = reinterpret_cast<Address>(drawer);
    if (!Read(d, 1700) || At<Address>(d) != DrawerTable || At<std::uint8_t>(d + 36)) return;
    const auto needed = DrawReserve(count, At<unsigned>(d + 8), At<unsigned>(d + 24));
    auto &cursor = *reinterpret_cast<unsigned **>(g_GpuCmdPtr_addr);
    auto *end = *reinterpret_cast<unsigned **>(g_GpuCmdEnd_addr);
    if (!needed || !Fits(reinterpret_cast<Address>(cursor), reinterpret_cast<Address>(end), needed + FollowingReserve) ||
        !Read(reinterpret_cast<Address>(cursor), needed)) return;
    auto *info = const_cast<NwLytDrawInfo *>(&node.draw_info);
    // 通常の再生と同じ Begin (shader と実際の投影) から始める。切り抜きは直前の純正の印のもの。
    reinterpret_cast<void (*)(NwLytDrawer *, NwLytDrawInfo *, unsigned)>(BeginReplay)(drawer, info, 0);
    for (unsigned i = 0; i < 4; ++i) if (visible & (1u << i)) {
        alignas(8) NwLytMaterial material;
        alignas(8) NwLytPicture copy;
        Clone(source, parent, marks[i], i, copy, material);
        // native は行列・UV・頂点色を CPU バッチへ値コピーする。GPU が読むのは純正テクスチャと記録済み命令のみ。
        cursor = reinterpret_cast<nwlyt_Picture_DrawToCommandList_t>(nwlyt_Picture_DrawToCommandList_addr)(
            &copy, cursor, info, reinterpret_cast<NwLytDrawContext *>(drawer));
    }
    // 終了入口自身が global cursor へ結果を書き戻す。残りのバッチを書いて通常の状態に戻る。
    reinterpret_cast<unsigned *(*)(NwLytDrawer *, unsigned)>(DrawerEnd)(drawer, 0);
}
} // namespace
Result Wire() {
    const bool ok = VerifyNative(checks);
    ready.Set(ok);
    return ok ? Result::Ok : Result::Unsupported;
}
Result Set(bool on) {
    if (on && (!ready.Get() || !map_collapse::Available())) return Result::Unsupported;
    enabled.Set(on);
    return Result::Ok;
}
bool Active() { return enabled.Get(); }
void Shutdown() { enabled.Set(false); ready.Set(false); }

void Replay(Address part, const SsysMaLayoutNode &node) {
    if (!ready.Get() || !enabled.Get() || !Read(part, 46060) ||
        node.root != At<NwLytPane *>(part + OwnLayout + offsetof(SsysMaLayoutNode, root)) || !node.record_bytes ||
        node.command_capacity_bytes != 4096 || node.record_bytes > node.command_capacity_bytes) return;
    auto *own = At<NwLytPane *>(part + OwnPane);
    if (!PaneOk(node.root) || !(node.root->flags & 1u) || !PaneOk(own) || !(own->flags & 1u) || !PaneOk(own->parent)) return;
    NwLytPicture *source = nullptr;
    unsigned budget = 16;
    if (!FindPicture(own, source, budget, 0) || !AtlasPicture(source) || !source->uv_calculated || source->uv_output_count > 6 ||
        !(source->material->flags & 4u)) return;
    // 材質は元の読み込み済み資源の参照を含む。UV再計算はしない。色の変更は独立した Picture だけ。
    if (!std::isfinite(source->pane.width) || !std::isfinite(source->pane.height) ||
        source->pane.width <= 0.f || source->pane.width > 64.f || source->pane.height <= 0.f || source->pane.height > 64.f)
        return;
    const View view = ReadView(part);
    const Point self{own->translate[0], own->translate[1]};
    if (!std::isfinite(self.x) || !std::isfinite(self.y)) return;
    // 元のマーカーの画面内の変形も保存する。XY の差に親行列を適用するだけ。
    std::array<Point, 4> marks{};
    const auto visible = ReadPeers(view, self, source->pane.width, source->pane.height, marks);
    DrawMarks(node, *source, own->parent->global_mtx, marks, visible);
}

void ReplayMap(Address part, const SsysMaLayoutNode &node) {
    if (!ready.Get() || !enabled.Get() || !Read(part, 46060)) return;
    const auto *native = At<SsysMaLayoutNode *>(part + 45812);
    if (!Read(reinterpret_cast<Address>(native), sizeof(*native)) || native->root != node.root ||
        !node.record_bytes || node.record_bytes > node.command_capacity_bytes) return;
    // 地図により本人の印自体は作られない。常設の種類0のアイコンも同じ純正アトラスから作られている。
    auto *borrowed = At<NwLytPane *>(part + OtherPane);
    auto *map = At<NwLytPane *>(part + 45900);
    if (!PaneOk(borrowed) || !PaneOk(map) || !(map->flags & 1u)) return;
    unsigned budget = 16;
    NwLytPicture *source = nullptr;
    if (!FindPicture(borrowed, source, budget, 0, false) || !AtlasPicture(source)) return;
    std::array<float, 3> xyz{};
    Point self;
    const auto view = ReadView(part);
    if (!player::Position(xyz) || !Project(view, xyz[0], xyz[2], self)) return;
    alignas(8) NwLytMaterial material;
    alignas(8) NwLytPicture picture = *source;
    material = *source->material;
    picture.material = &material;
    // 純正の N_mpi_00 の種類13の位置（Y=2）、P_mpi_00 の16×16と実際の材質UV。
    // ゲームに載っている別の絵とアニメは変更しない。
    picture.pane.width = picture.pane.height = 16.f;
    picture.pane.global_alpha = map->global_alpha;
    picture.pane.base_position = 0x14;
    if (!picture.pane.global_alpha) return;
    std::memcpy(picture.pane.global_mtx, map->global_mtx, sizeof(picture.pane.global_mtx));
    Shift(picture.pane.global_mtx, map->global_mtx, {self.x, self.y + 2.f});
    for (auto &c : picture.vertex_colors) c = 0xFFFFFFFFu;
    OwnIconUV(picture, material);
    std::array<Point, 4> marks{};
    const auto visible = ReadPeers(view, self, 0.f, 0.f, marks);
    DrawMarks(node, picture, map->global_mtx, marks, visible);
}
} // namespace gohan::game::map_players
