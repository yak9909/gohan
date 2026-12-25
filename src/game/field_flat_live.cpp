#include "game/field_flat_live.hpp"
#ifdef GOHAN_DEV
#include "game/field_flat_rules.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/town_buildings.hpp"
#include <3ds.h>
#include <algorithm>
#include <string_view>

namespace gohan::game::field_flat_live {
namespace {
using Address = std::uintptr_t;
using field_flat::Curve;
using field_flat::Matrix;
constexpr Address Background = 0x0094A80C;  // 屋外の背景の管理役
constexpr Address CurveValues = 0x009A55F4; // 半径、奥行き 1 あたりの角度
constexpr Address CellMatrix = 0x004DBFE8;  // (行列, 列, 行) 区画を並べる行列。平らな時の値は field_view が替えている
constexpr Address SetMatrix = 0x004ED794, UpdateNode = 0x004ECFEC, QueueCopy = 0x007B0044;
constexpr CodeCheck Checks[] = {{SetMatrix, 24, 0x004CDD62}, {UpdateNode, 24, 0xC8DBA8E7}, {QueueCopy, 32, 0xA21954E1}, {generated::Field_MarkDirty_addr, 32, 0x4B1B7E54}};
// 背景の管理役の中
constexpr unsigned AllReady = 0x14, CellsAt = 0x2C, CellStride = 0xA8, CellRow = 0x498, CellModel = 0x0C;
constexpr unsigned HoldersAt = 0x205C, HolderStride = 0x108, HolderRow = 0x738, HolderData = 8, ManagerBytes = 0x52EC;
constexpr unsigned Side = 7, Rows = 6, Tiles = 16; // 区画は 7×6。1 区画は 16×16 マス
// 影の命令。1 区画・1 つの建物の命令は {番地, 語数}
constexpr Address ShadowOwner = 0x0094A44C, LandShadows = 0x0094A450, BuildingShadows = 0x0094A458;
constexpr unsigned ShadowColumns = 0x5C, ShadowRows = 0x60, ShadowBuildings = 0x64;
// 建物の管理役の中の、影の表と同じ並びの一覧 {数, 上限, 配列}
constexpr unsigned ShadowedList = 0x67CC, MostShadowed = 128;
// 行列を持つ節の仮想表（モデル・骨のあるモデル・ただの節）
constexpr std::uint32_t NodeClasses[] = {0x008FBD00, 0x008FB848, 0x008FB87C};
constexpr unsigned NodeResource = 8, NodeParent = 0x0C, NodeMatrix = 0x4C, NodeBytes = 0x80;
// 動く物の一覧と、1 つの中身
constexpr unsigned Slots = 0x400, SlotStride = 20, ActorDead = 0x0F, ActorPosition = 0x14, ActorFirst = 0x40, ActorBytes = 0x1000, BridgeModel = 0x8C;
constexpr unsigned AcresPerFrame = 3; // ゲームも、後から読む区画は 1 フレームに 3 つまで。GPU の仕事の列をあふれさせない
// GPU の仕事の列。ゲームは、あふれるかを確かめずに足すので、空きを見てから使う。
constexpr Address GpuWork = 0x00AD995C;
constexpr unsigned WorkCapacity = 0x1C, WorkCount = 0x20, WorkForAcre = 10, WorkForBridges = 24, WorkSpare = 8; // 1 区画の頂点の束は 10 個まで
constexpr Address BuildingStep = 0x0094A6BC; // 建物を作り終えていれば 0xFF
constexpr std::uint32_t VramFirst = 0x1F000000, VramLast = 0x1F600000;

bool ready = false, to_flat = false;
Address manager = 0;
unsigned next = 0, stuck = 0;
constexpr unsigned StuckLimit = 120; // これだけ続けて送れなければ、あきらめる
Report report;

std::uint32_t Word(Address at) { return *reinterpret_cast<const std::uint32_t *>(at); }
bool Heap(Address at, std::uint32_t bytes) { return memory::IsHeapPointer(at) && memory::Readable(at, bytes); }
Curve Town() { return {*reinterpret_cast<const float *>(CurveValues), *reinterpret_cast<const float *>(CurveValues + 4)}; }

bool Room(unsigned work) {
    const Address list = Word(GpuWork);
    if (!memory::Readable(list, WorkCount + 4)) return false;
    const auto most = Word(list + WorkCapacity), used = Word(list + WorkCount);
    return used < most && most - used >= work + WorkSpare;
}
// 頂点を替えた後、GPU が読む所まで届ける。
void Send(field_flat::Sheet &sheet, Address data) {
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, data, sheet.Size());
    sheet.EachStream([&](std::uint32_t raw, std::uint32_t bytes, std::uint32_t copy) {
        if (copy >= VramFirst && copy < VramLast && bytes <= VramLast - copy)
            reinterpret_cast<int (*)(std::uint32_t, std::uint32_t, std::uint32_t)>(QueueCopy)(std::uint32_t(data + raw), copy, bytes);
    });
}
bool Reshape(Address data) {
    if (!Heap(data, 0x14)) return false;
    const std::uint32_t size = Word(data + 12);
    if (!memory::Readable(data, size)) return false;
    field_flat::Sheet sheet(reinterpret_cast<std::uint8_t *>(data), size);
    if (sheet.Done() == to_flat) return true; // もうその形
    if (!(to_flat ? sheet.Flatten(Town()) : sheet.Bend(Town()))) return false;
    Send(sheet, data);
    return true;
}
void Put(Address node, const Matrix &matrix) {
    const std::uint32_t holder[2] = {0, std::uint32_t(node)};
    const auto at = reinterpret_cast<Address>(holder);
    reinterpret_cast<void (*)(Address, const float *)>(SetMatrix)(at, matrix.v);
    reinterpret_cast<void (*)(Address)>(UpdateNode)(at);
}
bool IsNode(Address node) {
    if (!Heap(node, NodeBytes) || Word(node + NodeParent)) return false; // 親のある節は、親と一緒に動く
    const auto kind = Word(node);
    return std::find(std::begin(NodeClasses), std::end(NodeClasses), kind) != std::end(NodeClasses);
}
// 動かない屋外の物（建物・公共事業・看板など）の型か。"14AcStrcFieldObj" のように、長さの後に名前が続く。
bool IsStructure(Address actor, bool &bridge) {
    const Address table = Word(actor);
    if (table < 4 || !memory::Readable(table - 4, 4)) return false;
    const Address info = Word(table - 4);
    if (!memory::Readable(info, 8)) return false;
    const Address text = Word(info + 4);
    if (!memory::Readable(text, 16)) return false;
    std::string_view name(reinterpret_cast<const char *>(text), 16); // 見分けるのに足りる長さ
    while (!name.empty() && name[0] >= '0' && name[0] <= '9') name.remove_prefix(1);
    bridge = name.starts_with("AcStrcBridge");
    return name.starts_with("AcStrc") || name.starts_with("AcHomeTicket"); // 役場の家の切符の機械
}
// 節のモデルが入っているファイルの先頭。モデルはファイルの初めの方にある。
Address FileOf(Address node) {
    constexpr std::uint32_t Magic = 0x58464743, Most = 0x2000; // "CGFX"
    const Address model = Word(node + NodeResource);
    if (!Heap(model, 4)) return 0;
    for (Address at = model; at > model - Most; at -= 4) {
        if (!memory::Readable(at, 0x14)) return 0;
        if (Word(at) == Magic) return Word(at + 12) > model - at ? at : 0;
    }
    return 0;
}
enum class Kind { Usual, Turned, Shell }; // Turned: 回すだけで置いてある。Shell: 丸みに乗った形の橋
Matrix Convert(const Matrix &now, Kind kind, const float *actor) {
    const auto curve = Town();
    if (kind == Kind::Shell) return field_flat::BridgeMatrix(curve, actor[0], actor[2], to_flat);
    if (kind == Kind::Turned) return field_flat::Turn(now, field_flat::AngleOf(curve, actor[2]) * (to_flat ? -1.0f : 1.0f));
    return to_flat ? field_flat::Straight(curve, now, actor[2]) : field_flat::Bent(curve, now);
}
// その物の部品として、つじつまの合う置き方か。違う物を触らない。
bool Classify(const Matrix &now, const float *actor, Kind &kind) {
    constexpr float Near = 512;
    if (now.v[7] == 0 && now.v[11] == 0) { // 回すだけで置いた物は、x だけが入っている
        kind = Kind::Turned;
        return std::fabs(now.v[3] - actor[0]) < 1;
    }
    const auto flat = to_flat ? field_flat::Straight(Town(), now, actor[2]) : now;
    kind = Kind::Usual;
    return std::fabs(flat.v[3] - actor[0]) < Near && std::fabs(flat.v[7] - actor[1]) < Near && std::fabs(flat.v[11] - actor[2]) < Near;
}
bool ShellBridge(Address actor) {
    const Address node = Word(actor + BridgeModel + 4);
    if (!IsNode(node)) return false;
    const Address file = FileOf(node);
    if (!file || !memory::Readable(file, Word(file + 12))) return false;
    field_flat::Sheet sheet(reinterpret_cast<std::uint8_t *>(file), Word(file + 12));
    if (!sheet.Done() && !sheet.OnShell(Town())) return false; // 普通の建物と同じ置き方の橋
    if (sheet.Done() != to_flat) Reshape(file); // 同じ形の橋は、ファイルを共有している
    return true;
}
void ConvertStructures() {
    const Address list = reinterpret_cast<Address>(*reinterpret_cast<generated::g_BaseMgr_t *>(generated::g_BaseMgr_addr));
    if (!Heap(list, Slots * SlotStride)) return;
    static Address seen[256]; // 同じ節を 2 度替えない
    unsigned count = 0;
    for (unsigned slot = 0; slot < Slots; ++slot) {
        const Address actor = Word(list + SlotStride * slot);
        bool bridge = false;
        if (!Heap(actor, ActorBytes / 4) || *reinterpret_cast<const std::uint8_t *>(actor + ActorDead) || !IsStructure(actor, bridge)) continue;
        const auto *position = reinterpret_cast<const float *>(actor + ActorPosition);
        const bool shell = bridge && ShellBridge(actor);
        // 中身の長さは分からないので、次の物の手前までで止める。
        Address end = actor + (memory::Readable(actor, ActorBytes) ? ActorBytes : ActorBytes / 4);
        for (unsigned other = 0; other < Slots; ++other) if (const Address o = Word(list + SlotStride * other); o > actor && o < end) end = o;
        for (Address at = actor + ActorFirst; at < end; at += 4) {
            const Address node = Word(at);
            if (!IsNode(node) || std::find(seen, seen + count, node) != seen + count) continue;
            Matrix now;
            __builtin_memcpy(now.v, reinterpret_cast<const void *>(node + NodeMatrix), sizeof(now.v));
            Kind kind = Kind::Shell;
            if (!(shell && at == actor + BridgeModel + 4) && !Classify(now, position, kind)) { ++report.left; continue; }
            if (count == std::size(seen)) { ++report.left; return; }
            ++report.parts;
            seen[count++] = node;
            Put(node, Convert(now, kind, position));
        }
    }
}
// 影の命令には、作った時の行列が 1 つ入っている。
void ConvertBuildingShadows() {
    const Address owner = Word(ShadowOwner), table = Word(BuildingShadows);
    const Address strc = reinterpret_cast<Address>(*reinterpret_cast<generated::g_BsStrcMgr_t *>(generated::g_BsStrcMgr_addr));
    if (!Heap(owner, ShadowBuildings + 4) || !Heap(strc + ShadowedList, 12)) return;
    const unsigned count = Word(owner + ShadowBuildings), actors = Word(strc + ShadowedList);
    const Address array = Word(strc + ShadowedList + 8);
    if (!count || count > MostShadowed || !Heap(table, count * 8) || !Heap(array, actors * 4)) return;
    for (unsigned i = 0; i < std::min(count, actors); ++i) {
        const Address commands = Word(table + 8 * i), actor = Word(array + 4 * i);
        const unsigned words = Word(table + 8 * i + 4);
        bool bridge = false;
        if (!words || !Heap(commands, words * 4) || !Heap(actor, ActorBytes / 4) || !IsStructure(actor, bridge)) continue;
        field_flat::ShadowMatrix shadow({reinterpret_cast<std::uint32_t *>(commands), words});
        Matrix now;
        Kind kind = Kind::Shell;
        const auto *position = reinterpret_cast<const float *>(actor + ActorPosition);
        if (!shadow.Read(now) || (!(bridge && ShellBridge(actor)) && !Classify(now, position, kind))) { ++report.left; continue; }
        ++report.shadows;
        shadow.Write(Convert(now, kind, position));
    }
}
bool ConvertAcre(unsigned x, unsigned y) {
    const Address cell = manager + CellsAt + CellRow * y + CellStride * x;
    if (!*reinterpret_cast<const std::uint8_t *>(cell)) return false; // これから読む区画は、読んだ時に開かれる
    // 頂点を読めない形の区画は、読み込みの時も丸いまま並べている。
    ++(Reshape(Word(manager + HoldersAt + HolderRow * y + HolderStride * x + HolderData)) ? report.acres : report.failed);
    Matrix matrix{};
    reinterpret_cast<int (*)(float *, unsigned, unsigned)>(CellMatrix)(matrix.v, x, y);
    if (const Address node = Word(cell + CellModel + 4); IsNode(node)) Put(node, matrix);
    const Address owner = Word(ShadowOwner), table = Word(LandShadows);
    if (Heap(owner, ShadowRows + 4) && Heap(table, 4 * Side) && x < Word(owner + ShadowColumns) && y < Word(owner + ShadowRows)) {
        const Address row = Word(table + 4 * x);
        if (Heap(row, 8 * Rows)) {
            const Address commands = Word(row + 8 * y);
            const unsigned words = Word(row + 8 * y + 4);
            if (words && Heap(commands, words * 4)) field_flat::ShadowMatrix({reinterpret_cast<std::uint32_t *>(commands), words}).Write(matrix);
        }
    }
    // 木・花・落ちている物の行列は、作る時に決まる。
    for (unsigned ty = 0; ty < Tiles; ++ty) for (unsigned tx = 0; tx < Tiles; ++tx)
        reinterpret_cast<void (*)(unsigned, unsigned, unsigned)>(generated::Field_MarkDirty_addr)(x * Tiles + tx, y * Tiles + ty, 1);
    return true;
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
bool Can() {
    if (!ready || manager || !town::InVillage() || !field_flat::Usable(Town())) return false;
    const Address now = Word(Background);
    return Heap(now, ManagerBytes) && *reinterpret_cast<const std::uint8_t *>(now + AllReady) &&
           *reinterpret_cast<const std::uint8_t *>(BuildingStep) == 0xFF && Room(WorkForBridges);
}
void Start(bool flat) {
    to_flat = flat;
    report = {};
    stuck = 0;
    if (const Address list = Word(GpuWork); memory::Readable(list, WorkCount + 4)) report.capacity = Word(list + WorkCapacity), report.used = Word(list + WorkCount);
    manager = Word(Background);
    next = 0;
    ConvertBuildingShadows(); // 橋の形を見分けるので、どちらが先でもよい
    ConvertStructures();
}
bool Step(Report &out) {
    if (!manager) return false;
    if (Word(Background) != manager) { manager = 0; return false; } // 部屋を出た。次の部屋は、初めから新しい形で作られる
    const unsigned before = next;
    for (unsigned done = 0; done < AcresPerFrame && next < Side * Rows && Room(WorkForAcre); ++next) done += ConvertAcre(next % Side, next / Side);
    stuck = next == before ? stuck + 1 : 0;
    if (next < Side * Rows && stuck < StuckLimit) return false;
    report.finished = next == Side * Rows;
    manager = 0;
    out = report;
    return true;
}
bool Busy() { return manager != 0; }
void Shutdown() { manager = 0; ready = false; }
} // namespace gohan::game::field_flat_live
#endif
