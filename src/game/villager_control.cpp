#include "game/villager_control.hpp"
#ifdef GOHAN_DEV
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/villager_chop.hpp"
#include <cstdlib>
#include <utility>

namespace gohan::game::villager {
namespace {
using namespace generated;
template <class T> T &At(std::uintptr_t base, std::uint32_t offset) { return *reinterpret_cast<T *>(base + offset); }

// 動いている物の一覧（村の建物と同じ管理役）。
constexpr unsigned Slots = 0x400, SlotStride = 20;
constexpr std::uint32_t ActorId = 0x04, ActorDestroying = 0x0F, ActorPosition = 0x14;
// 住民: 下位の動作、立ち止まる以外の動作の番号、止まらずに続ける印、今の動作が済んだ印、上位の制御。
constexpr std::uint32_t Action = 0x78, ActionKind = 0xA8, ActionContinue = 0x9F, ActionDone = 0x554, Control = 0x1334;
constexpr std::uint32_t Route = 0x2CDC, RouteActive = 0x4650, Purpose = 0x4651, GoalX = 0x4652, GoalY = 0x4653;
constexpr std::uint32_t RouteFirst = 0x04, RouteEnd = 0x08, RouteWide = 0x1978; // Route の中
constexpr std::uint8_t PurposeNone = 5;
// 制御: 住民、ふるまいの表、その番号。
constexpr std::uint32_t ControlActor = 0x1960, ControlRow = 0x1970, ControlKind = 0x1975;
// 屋外のモジュール（読み込む場所は毎回変わる）の先頭からの位置。
constexpr std::uint32_t VillagerVtable = 0x98138, VillagerDtor = 0x79918, NormalRow = 0x8DFF4, NormalStep = 0x69C64;
constexpr std::uint32_t ChangeKind = 0x4109C, MakeRoute = 0x3E100, PeekRoute = 0x3E9D0, TakeRoute = 0x3EC88, RunRow = 0x40F30;
struct Word { std::uint32_t offset, value; };
constexpr Word ModuleWords[] = {{ChangeKind, 0xE3510033}, {MakeRoute, 0xE92D45F0}, {PeekRoute, 0xE59F10F4}, {TakeRoute, 0xE59F2094},
                                {NormalStep, 0xE92D4FF0}, {RunRow, 0xE2801B06}, {RunRow + 0xAC, 0xE7912000}, {RunRow + 0xF4, 0xE12FFF11}};
// 本体の側。歩く速さと、向きの指定なし（0 の語）はゲームの普段の歩きと同じ物。
constexpr std::uintptr_t StopAction = 0x006E8F48, WalkAction = 0x006E8FA0, CanStand = 0x0051BA60, PlayerOnCell = 0x0051C968, ClearRouteBusy = 0x006A11E0;
constexpr std::uintptr_t RouteBusy = 0x0094A14C, WalkOption = 0x0094D7D4;
constexpr float WalkSpeed = 0.75f;
constexpr CodeCheck Checks[] = {{StopAction, 32, 0x231F84DB}, {WalkAction, 32, 0x680A0D74}, {CanStand, 32, 0xCD4860E9},
                                {PlayerOnCell, 32, 0xAA30FB9E}, {ClearRouteBusy, 32, 0xE42EE4C0}};
constexpr unsigned ReleaseWait = 60; // 普段へ戻すのを、住民の更新に任せて待つフレーム数

// 木を切る。オノの 1 打はプレイヤーと同じ関数で、頼む・返事を見る・当てる、の 3 つに分かれている。
constexpr std::uintptr_t HoldAction = 0x006ECF44, AnimAction = 0x006E9B50, TurnAction = 0x006E8F04, AngleTo = 0x0057AE28;
constexpr std::uintptr_t AxeCanCut = 0x00767A70, AxeReaches = 0x00613684, AxePoll = 0x00596C84, AxeApply = 0x00596BA4;
constexpr std::uintptr_t AnimInfo = 0x006E4A34, AnimCrossed = 0x007453E4, PlaySound = 0x001C116C, TurnOption = 0x0094D7DA;
constexpr CodeCheck ChopChecks[] = {{HoldAction, 32, 0x65DB354B}, {AnimAction, 32, 0xC12B0FD0}, {TurnAction, 32, 0x10E7FD49},
                                    {AngleTo, 32, 0xAD8329FC}, {AxeCanCut, 32, 0x37469B9A}, {AxeReaches, 32, 0x78BAEB8B},
                                    {AxePoll, 32, 0xA2BF4D55}, {AxeApply, 32, 0xDDBE8968}, {Player_BeginFieldObjAction_addr, 32, 0x0C98E81B},
                                    {AnimInfo, 32, 0xF1881C5B}, {AnimCrossed, 32, 0xF5451155}, {PlaySound, 32, 0x5B86A052}};
constexpr std::uint8_t KindTurn = 4, KindAnim = 13, KindHold = 18;
// 住民の持ち物は、動作が変わるたびにこの欄が指す品へ戻される。普段は住民のセーブの中を指すので、
// 品を書き換えずに、指す先だけを預かっている間オノへ向ける。
constexpr std::uint32_t HeldSource = 0x5A4, Model = 0x68, Voice = 0x9B4;
constexpr std::uint32_t ModelAnims = 0x70, ModelSlots = 0xE0, ModelSlotStride = 24; // Model の中
alignas(4) constexpr std::uint16_t Axe[2] = {0x334D, 0};
constexpr int AxeSwing = 0x5D, AxeHit = 0x5F, ChopRange = 16, MapCells = 128;
constexpr float AxeHitFrame = 9.0f, AnimBlend = 6.0f; // 当たるコマは、プレイヤーのオノと同じ
constexpr std::uint32_t AxeHitSound = 0x010005C3;
constexpr std::uint8_t FlagFelled = 0x20;

// 居場所を変える。仮想表の「位置を移す」関数、家の中のふるまい、扉の順番待ちの印、住民のセーブの中の居場所の欄。
constexpr std::uint32_t MoveSlot = 0xB8, MoveTo = 0x792CC, DoorWait = 0x19A4, SaveData = 0x1028, Place = 0x250F;
constexpr std::uint8_t KindAway = 1, KindHome = 4, PlaceHome = 2, PlaceHomeLate = 23, PlaceComeOut = 4;
constexpr unsigned MaxOutside = 5, ComeOutWait = 900;

// ゲームのふるまいの表 1 行と同じ形。始めの 2 組は使わず、毎フレームの関数だけを置く。
struct Row { std::uint32_t begin[4]; void (*step)(std::uintptr_t control); std::uint32_t adjust; };
static_assert(sizeof(Row) == 24);
void Drive(std::uintptr_t control);
const Row own_row{{}, Drive, 0};

bool wired = false, chop_wired = false, releasing = false;
unsigned release_frames = 0;
std::uintptr_t actor = 0, module = 0;
std::uint32_t actor_id = 0;
Walk walk;
Walk::State reported = Walk::State::Idle;
Chop chop;
bool chop_reported = true, chop_borrowed = false; // borrowed: 切らせるために自分で預かった
std::uint32_t held_source = 0;                    // 差し替える前に HeldSource が指していた所。0 なら差し替えていない
int strike_slot = -1;                             // 返事待ちの 1 打。返さないと 4 つの枠が詰まり、プレイヤーのオノも効かなくなる
Cell strike_cell;
struct ComingOut { std::uint8_t *place; std::uintptr_t object; std::uint32_t id; std::uint8_t before; unsigned frames; };
ComingOut coming[MaxOutside]{};

std::uintptr_t ModuleOf(std::uintptr_t object) {
    const auto vtable = At<const std::uint32_t>(object, 0);
    if (vtable <= VillagerVtable) return 0;
    const auto base = vtable - VillagerVtable;
    if (!memory::Readable(vtable, 4) || At<const std::uint32_t>(vtable, 0) != base + VillagerDtor) return 0;
    for (const auto &word : ModuleWords)
        if (!memory::Readable(base + word.offset, 4) || At<const std::uint32_t>(base, word.offset) != word.value) return 0;
    return base;
}
template <class F> void EachActor(F found) {
    const auto manager = reinterpret_cast<std::uintptr_t>(*reinterpret_cast<g_BaseMgr_t *>(g_BaseMgr_addr));
    if (!memory::IsHeapPointer(manager)) return;
    for (unsigned slot = 0; slot < Slots; ++slot) {
        const auto object = At<const std::uintptr_t>(manager, SlotStride * slot);
        if (memory::IsHeapPointer(object) && !At<const std::uint8_t>(object, ActorDestroying) && found(object)) return;
    }
}
// 覚えた番地は、今の一覧に同じ番号で残っている時だけ使う。
bool Listed(std::uintptr_t wanted, std::uint32_t id) {
    bool listed = false;
    if (wanted) EachActor([&](std::uintptr_t object) { return listed = object == wanted && At<const std::uint32_t>(object, ActorId) == id; });
    return listed;
}
bool Alive() { return Listed(actor, actor_id); }
std::uint32_t &RowOf(std::uintptr_t object) { return At<std::uint32_t>(object + Control, ControlRow); }
bool Ours() { return RowOf(actor) == reinterpret_cast<std::uintptr_t>(&own_row); }
// 指す先を戻せば、次の動作の時にゲームが持ち物を元へ戻す。住民がいる時だけ呼ぶ。
void RestoreHeld() {
    if (held_source) At<std::uint32_t>(actor, HeldSource) = held_source;
    held_source = 0;
}
void Forget() {
    actor = module = 0;
    releasing = chop_borrowed = false;
    held_source = 0;
    walk.Cancel(); chop.Cancel();
    reported = Walk::State::Idle;
    chop_reported = true;
}
void ClearRoute() {
    At<std::uint8_t>(actor, RouteActive) = 0;
    At<std::uint8_t>(actor, Purpose) = PurposeNone;
}
// 住民の更新が来ない時と終了の時。ゲームの関数を呼ばず、普段の表へ直接向け直す。
void Restore() {
    RowOf(actor) = module + NormalRow;
    ClearRoute();
    RestoreHeld();
}
void ToWorld(Cell cell, float *position) { reinterpret_cast<void (*)(float *, int, int)>(Field_XYToWorld_addr)(position, cell.x, cell.y); }
Cell ToCell(const float *position) {
    Cell cell;
    reinterpret_cast<Field_WorldToCellXZ_t>(Field_WorldToCellXZ_addr)(&cell.x, &cell.y, position);
    return cell;
}
// 普段の歩きと同じ 2 つの条件。後の方は、プレイヤーが立っているマス。
bool Free(Cell cell) {
    return reinterpret_cast<int (*)(int, int)>(CanStand)(cell.x, cell.y) && !reinterpret_cast<int (*)(int, int)>(PlayerOnCell)(cell.x, cell.y);
}
std::uint16_t Angle(const float *from, const float *to) {
    return static_cast<std::uint16_t>(reinterpret_cast<unsigned (*)(const float *, const float *)>(AngleTo)(from, to));
}

const WalkPort port{
    [] { return At<const std::uint8_t>(actor, ActionKind) != 0; },
    [] { reinterpret_cast<int (*)(std::uintptr_t, unsigned)>(StopAction)(actor + Action, 0); },
    [] { return At<const std::uint8_t>(actor, ActionDone) != 0; },
    [] { At<std::uint8_t>(actor, ActionContinue) = 1; },
    [] { return At<const std::uint8_t>(RouteBusy, 0) != 0; },
    [](Cell to) {
        At<std::int8_t>(actor, GoalX) = static_cast<std::int8_t>(to.x);
        At<std::int8_t>(actor, GoalY) = static_cast<std::int8_t>(to.y);
        const bool made = reinterpret_cast<int (*)(std::uintptr_t)>(module + MakeRoute)(actor + Control) != 0;
        if (made) At<std::uint8_t>(actor, RouteActive) = 1;
        return made;
    },
    [] { return ToCell(&At<const float>(actor, ActorPosition)); },
    [](Cell &to) {
        // 近い道（広域の印が 0）は、空の時にゲームの関数が列の手前を読むので、先に確かめる。
        const auto route = actor + Route;
        if (!At<const std::uint8_t>(route, RouteWide) && At<const std::uint32_t>(route, RouteFirst) == At<const std::uint32_t>(route, RouteEnd)) return false;
        // 見る方は、長い道の次の区切りの読み込みも兼ねる。0 は「無い」。
        if (!(reinterpret_cast<int (*)(std::uintptr_t)>(module + PeekRoute)(actor + Route) & 0xFFFF)) return false;
        const auto cell = static_cast<unsigned>(reinterpret_cast<int (*)(std::uintptr_t)>(module + TakeRoute)(actor + Route));
        to = {int(cell & 0xFF), int(cell >> 8 & 0xFF)};
        return true;
    },
    [](Cell to) {
        if (!Free(to)) return false;
        float position[3];
        ToWorld(to, position);
        // 最後から 2 つ目はスタックで渡る 0、速さは小数の引数。
        reinterpret_cast<int (*)(std::uintptr_t, unsigned, const float *, const void *, int, float)>(WalkAction)(
            actor + Action, 0, position, reinterpret_cast<const void *>(WalkOption), 0, WalkSpeed);
        return true;
    },
};

bool Finished(std::uint8_t kind) { return At<const std::uint8_t>(actor, ActionKind) == kind && At<const std::uint8_t>(actor, ActionDone); }
// 今のアニメの枠。選び方は、アニメを出す動作の中と同じ（2 番目の枠に体を動かすアニメが無ければ 2 番目）。
struct Anim { int id; std::uintptr_t slot; };
Anim CurrentAnim() {
    const auto model = At<const std::uintptr_t>(actor, Model);
    const auto second = At<const std::uint16_t>(model, ModelAnims + 2);
    const bool use_second = second != 0x276 &&
        !(At<const std::uint8_t>(reinterpret_cast<std::uintptr_t (*)(unsigned)>(AnimInfo)(second), 15) & 3);
    return {At<const std::uint16_t>(model, ModelAnims + 2 * use_second), model + ModelSlots + ModelSlotStride * use_second};
}
void Play(int id) {
    reinterpret_cast<int (*)(std::uintptr_t, unsigned, int, int, int, float, float)>(AnimAction)(actor + Action, 0, id, 0, 0, 0.0f, AnimBlend);
}
bool Choppable(Cell tree) {
    if (tree.x < 0 || tree.y < 0 || tree.x >= MapCells || tree.y >= MapCells) return false;
    const auto field = static_cast<std::uintptr_t>(reinterpret_cast<Field_GetMapManager_t>(Field_GetMapManager_addr)());
    if (!field) return false;
    const auto item = reinterpret_cast<const std::uint16_t *(*)(std::uintptr_t, int, int, int)>(Field_GetItemAtXY_addr)(field, tree.x, tree.y, 0);
    return item && reinterpret_cast<int (*)(const std::uint16_t *)>(AxeCanCut)(item);
}
unsigned NearTrees(Cell *out, unsigned max) {
    const Cell here = port.here();
    const auto distance = [&](Cell cell) { return (cell.x - here.x) * (cell.x - here.x) + (cell.y - here.y) * (cell.y - here.y); };
    unsigned count = 0;
    for (int dy = -ChopRange; dy <= ChopRange; ++dy) for (int dx = -ChopRange; dx <= ChopRange; ++dx) {
        const Cell tree{here.x + dx, here.y + dy};
        if ((count == max && distance(tree) >= distance(out[count - 1])) || !Choppable(tree)) continue;
        unsigned at = count < max ? count++ : count - 1;
        for (; at && distance(out[at - 1]) > distance(tree); --at) out[at] = out[at - 1];
        out[at] = tree;
    }
    return count;
}
// 頼んだ 1 打の返事を見る。待ち以外なら、ゲームが枠を空ける。
bool SettleStrike() {
    const int answer = reinterpret_cast<int (*)(int)>(AxePoll)(strike_slot);
    if (answer == 1) return false;
    strike_slot = -1;
    if (answer != 2) return false;
    reinterpret_cast<void (*)(int, int, int)>(AxeApply)(0, strike_cell.x, strike_cell.y);
    return true;
}
Strike StrikeTree(Cell tree) {
    if (strike_slot >= 0) return Strike::Missed;
    const int slot = reinterpret_cast<int (*)(int, int, int)>(Player_BeginFieldObjAction_addr)(tree.x, tree.y, 1);
    if (slot < 0) return Strike::Missed;
    strike_slot = slot;
    strike_cell = tree;
    const bool felled = reinterpret_cast<const DropData *>(g_DropDataTable_addr)[slot].Flags & FlagFelled; // 枠が空く前に読む
    if (!SettleStrike()) return Strike::Missed; // 通信していなければ、すぐ返事が来る。待ちなら Step が片付ける
    reinterpret_cast<void (*)(std::uintptr_t, std::uint32_t)>(PlaySound)(actor + Voice, AxeHitSound);
    return felled ? Strike::Felled : Strike::Hit;
}
const ChopPort chop_port{
    port, NearTrees, Choppable,
    [](Cell stand, Cell tree) {
        if (stand.x < 0 || stand.y < 0 || stand.x >= MapCells || stand.y >= MapCells || !Free(stand)) return false;
        float position[3];
        ToWorld(stand, position);
        return reinterpret_cast<int (*)(int, int, const float *)>(AxeReaches)(tree.x, tree.y, position) != 0;
    },
    [](bool axe) {
        auto &source = At<std::uint32_t>(actor, HeldSource);
        if (axe && !held_source) {
            held_source = source;
            source = reinterpret_cast<std::uintptr_t>(Axe);
        } else if (!axe) RestoreHeld();
        reinterpret_cast<int (*)(std::uintptr_t, unsigned, std::uintptr_t)>(HoldAction)(actor + Action, 0, source);
    },
    [] { return Finished(KindHold); },
    [](Cell tree) {
        float position[3];
        ToWorld(tree, position);
        const std::uint16_t angle = Angle(&At<const float>(actor, ActorPosition), position);
        reinterpret_cast<int (*)(std::uintptr_t, unsigned, const std::uint16_t *, const void *, int, float)>(TurnAction)(
            actor + Action, 0, &angle, reinterpret_cast<const void *>(TurnOption), 0, AnimBlend);
    },
    [] { return Finished(KindTurn); },
    [] { Play(AxeSwing); },
    [] { Play(AxeHit); },
    [] { return Finished(KindAnim); },
    [] {
        const auto anim = CurrentAnim();
        return anim.id == AxeHit && reinterpret_cast<int (*)(std::uintptr_t, float)>(AnimCrossed)(anim.slot, AxeHitFrame);
    },
    StrikeTree,
};

// ゲームの住民の更新の中で、預かっている間だけ毎フレーム呼ばれる。
void Drive(std::uintptr_t control) {
    const auto object = At<const std::uintptr_t>(control, ControlActor);
    if (object != actor || releasing) {
        const auto base = object == actor ? module : ModuleOf(object);
        if (!base) return;
        At<std::uint8_t>(object, RouteActive) = 0;
        reinterpret_cast<void (*)(std::uintptr_t, unsigned)>(base + ChangeKind)(control, 0);
        At<std::uint8_t>(object, Purpose) = PurposeNone;
        if (object == actor) Forget();
        return;
    }
    if (chop.Busy()) chop.Step(chop_port);
    else if (walk.Busy()) walk.Step(port);
    else if (port.moving()) port.stop();
}
} // namespace

Result Wire() {
    wired = VerifyNative(Checks);
    chop_wired = wired && VerifyNative(ChopChecks);
    return wired ? Result::Ok : Result::Unsupported;
}
bool Holding() { return actor && !releasing; }
Result Hold() {
    if (!wired) return Result::Unsupported;
    if (actor) return releasing ? Result::NotReady : Result::Ok;
    std::array<float, 3> own;
    if (!clock::Offline() || !player::Position(own)) return Result::NotReady; // 多人数では相手の側と食い違う
    float best = 0;
    EachActor([&](std::uintptr_t object) {
        const auto base = ModuleOf(object);
        if (!base) return false;
        const auto control = object + Control;
        // 普段のふるまいの住民だけ。会話や行事の途中は預からない。
        if (At<const std::uintptr_t>(control, ControlActor) != object || At<const std::uint8_t>(control, ControlKind) != 0 ||
            RowOf(object) != base + NormalRow) return false;
        const float x = At<const float>(object, ActorPosition) - own[0], z = At<const float>(object, ActorPosition + 8) - own[2];
        const float distance = x * x + z * z;
        if (!actor || distance < best) { actor = object; module = base; best = distance; }
        return false;
    });
    if (!actor) return Result::NotReady;
    actor_id = At<const std::uint32_t>(actor, ActorId);
    walk.Cancel();
    reported = Walk::State::Idle;
    ClearRoute(); // 前の目的を残すと、途中で手放した時に、こちらの経路をその目的のまま続けてしまう
    RowOf(actor) = reinterpret_cast<std::uintptr_t>(&own_row);
    return Result::Ok;
}
void Release() {
    if (!Holding()) return;
    if (Alive()) RestoreHeld();
    walk.Cancel(); chop.Cancel();
    chop_reported = true;
    chop_borrowed = false;
    releasing = true;
    release_frames = 0;
}
Result WalkTo(const std::array<float, 3> &position) {
    if (!Holding() || chop.Busy()) return Result::NotReady;
    const Cell to = ToCell(position.data());
    if (to.x < 0 || to.y < 0 || to.x > 127 || to.y > 127) return Result::Failed; // 行き先の欄は符号付き 8 ビット
    reported = Walk::State::Idle;
    walk.Begin(to);
    return Result::Ok;
}
Result ChopTree() {
    if (!chop_wired) return Result::Unsupported;
    if (!clock::Offline()) return Result::NotReady;
    if (chop.Busy()) return Result::Ok;
    const bool borrow = !Holding();
    if (borrow) if (const auto result = Hold(); result != Result::Ok) return result;
    chop_borrowed = borrow;
    walk.Cancel();
    reported = Walk::State::Idle;
    chop.Begin();
    chop_reported = false;
    return Result::Ok;
}
Result Gather(unsigned &count) {
    count = 0;
    if (!chop_wired) return Result::Unsupported;
    std::array<float, 3> own;
    if (!clock::Offline() || !player::Position(own)) return Result::NotReady;
    const Cell center = ToCell(own.data());
    // 近すぎると身動きが取れないので、2 マス離れた所から埋める。
    constexpr int Rings[] = {2, 3, 1};
    unsigned ring = 0;
    int step = 0;
    const auto next = [&](Cell &out) {
        for (; ring < std::size(Rings); ++ring, step = 0) {
            const int r = Rings[ring], side = 2 * r + 1;
            while (step < side * side) {
                const Cell offset{step % side - r, step / side - r};
                ++step;
                if (std::abs(offset.x) != r && std::abs(offset.y) != r) continue;
                out = {center.x + offset.x, center.y + offset.y};
                if (out.x >= 0 && out.y >= 0 && out.x < MapCells && out.y < MapCells && Free(out)) return true;
            }
        }
        return false;
    };
    EachActor([&](std::uintptr_t object) {
        const auto base = ModuleOf(object);
        const auto control = object + Control;
        if (!base || At<const std::uintptr_t>(control, ControlActor) != object) return false;
        const auto kind = At<const std::uint8_t>(control, ControlKind);
        if (kind != 0 && kind != KindAway) return false; // 家の中・扉の途中・会話や行事の途中は動かさない
        if (object == actor && (releasing || walk.Busy() || chop.Busy())) return false;
        const auto move = At<const std::uint32_t>(At<const std::uint32_t>(object, 0), MoveSlot);
        if (move != base + MoveTo) return false;
        Cell cell;
        if (!next(cell)) return true;
        alignas(4) float position[3];
        ToWorld(cell, position);
        At<std::uint8_t>(object, RouteActive) = 0;
        reinterpret_cast<int (*)(std::uintptr_t, int, const float *, unsigned)>(move)(object, 0, position, Angle(position, own.data()));
        ++count;
        return false;
    });
    return Result::Ok;
}
Result SendOut(unsigned &count) {
    count = 0;
    if (!wired) return Result::Unsupported;
    if (!clock::Offline()) return Result::NotReady;
    EachActor([&](std::uintptr_t object) {
        const auto control = object + Control;
        if (!ModuleOf(object) || At<const std::uintptr_t>(control, ControlActor) != object ||
            At<const std::uint8_t>(control, ControlKind) != KindHome || At<const std::uint8_t>(control, DoorWait)) return false;
        const auto data = At<const std::uintptr_t>(object, SaveData);
        if (!data || !memory::Readable(data + Place, 1)) return false;
        auto &place = At<std::uint8_t>(data, Place);
        if (place != PlaceHome && place != PlaceHomeLate) return false; // 店などにいる
        for (auto &entry : coming) if (!entry.place) {
            entry = {&place, object, At<const std::uint32_t>(object, ActorId), place, 0};
            place = PlaceComeOut; // 家の中のふるまいが、時刻などの条件を見ずに外へ出す
            ++count;
            break;
        }
        return false;
    });
    return Result::Ok;
}
// 出てくればゲームが欄を書き直す。出られないまま残すとセーブに残るので、元の値へ戻す。
void WatchComingOut(bool stop) {
    for (auto &entry : coming) {
        if (!entry.place) continue;
        const bool readable = memory::Readable(reinterpret_cast<std::uintptr_t>(entry.place), 1);
        if (readable && *entry.place == PlaceComeOut) {
            if (!stop && ++entry.frames <= ComeOutWait && Listed(entry.object, entry.id)) continue;
            *entry.place = entry.before;
        }
        entry = {};
    }
}
Event Step() {
    WatchComingOut(false);
    if (strike_slot >= 0) SettleStrike();
    if (!actor) return Event::None;
    const bool alive = Alive();
    if (!alive || !Ours()) { // 表の差し替えはもう無い。持ち物の指す先だけは、住民が残っていれば戻す
        if (alive) RestoreHeld();
        const bool wanted = !releasing;
        Forget();
        return wanted ? Event::Lost : Event::None;
    }
    if (releasing) {
        if (++release_frames > ReleaseWait) { Restore(); Forget(); }
        return Event::None;
    }
    if (!clock::Offline()) { Release(); return Event::Lost; } // 預かっている間に通信が始まった
    if (!chop_reported && !chop.Busy()) {
        chop_reported = true;
        const auto state = chop.Get();
        if (chop_borrowed) Release();
        switch (state) {
        case Chop::State::Felled: return Event::Felled;
        case Chop::State::NoTree: return Event::NoTree;
        case Chop::State::NoPath: return Event::TreeNoPath;
        default: return Event::ChopFailed;
        }
    }
    if (std::exchange(reported, walk.Get()) == walk.Get()) return Event::None;
    switch (walk.Get()) {
    case Walk::State::Arrived: return Event::Arrived;
    case Walk::State::NoPath: return Event::NoPath;
    case Walk::State::Stuck: return Event::Stuck;
    default: return Event::None;
    }
}
void Shutdown() {
    // 表が gohan のメモリを指したまま終わると、次の更新で落ちる。
    if (Alive()) {
        if (Ours()) Restore();
        else RestoreHeld();
    }
    WatchComingOut(true);
    if (strike_slot >= 0) SettleStrike();
    Forget();
    wired = chop_wired = false;
}
} // namespace gohan::game::villager
#endif
