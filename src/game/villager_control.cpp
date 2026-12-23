#include "game/villager_control.hpp"
#ifdef GOHAN_DEV
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/villager_walk.hpp"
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

// ゲームのふるまいの表 1 行と同じ形。始めの 2 組は使わず、毎フレームの関数だけを置く。
struct Row { std::uint32_t begin[4]; void (*step)(std::uintptr_t control); std::uint32_t adjust; };
static_assert(sizeof(Row) == 24);
void Drive(std::uintptr_t control);
const Row own_row{{}, Drive, 0};

bool wired = false, releasing = false;
unsigned release_frames = 0;
std::uintptr_t actor = 0, module = 0;
std::uint32_t actor_id = 0;
Walk walk;
Walk::State reported = Walk::State::Idle;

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
bool Alive() {
    bool alive = false;
    if (actor) EachActor([&](std::uintptr_t object) { return alive = object == actor && At<const std::uint32_t>(object, ActorId) == actor_id; });
    return alive;
}
std::uint32_t &RowOf(std::uintptr_t object) { return At<std::uint32_t>(object + Control, ControlRow); }
bool Ours() { return RowOf(actor) == reinterpret_cast<std::uintptr_t>(&own_row); }
void Forget() { actor = module = 0; releasing = false; walk.Cancel(); reported = Walk::State::Idle; }
void ClearRoute() {
    At<std::uint8_t>(actor, RouteActive) = 0;
    At<std::uint8_t>(actor, Purpose) = PurposeNone;
}
// 住民の更新が来ない時と終了の時。ゲームの関数を呼ばず、普段の表へ直接向け直す。
void Restore() {
    RowOf(actor) = module + NormalRow;
    ClearRoute();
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
    [] {
        Cell cell;
        reinterpret_cast<Field_WorldToCellXZ_t>(Field_WorldToCellXZ_addr)(&cell.x, &cell.y, &At<const float>(actor, ActorPosition));
        return cell;
    },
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
        // 普段の歩きと同じ 2 つの条件。後の方は、プレイヤーが立っているマス。
        if (!reinterpret_cast<int (*)(int, int)>(CanStand)(to.x, to.y) ||
            reinterpret_cast<int (*)(int, int)>(PlayerOnCell)(to.x, to.y)) return false;
        float position[3];
        reinterpret_cast<void (*)(float *, int, int)>(Field_XYToWorld_addr)(position, to.x, to.y);
        // 最後から 2 つ目はスタックで渡る 0、速さは小数の引数。
        reinterpret_cast<int (*)(std::uintptr_t, unsigned, const float *, const void *, int, float)>(WalkAction)(
            actor + Action, 0, position, reinterpret_cast<const void *>(WalkOption), 0, WalkSpeed);
        return true;
    },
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
    if (walk.Busy()) walk.Step(port);
    else if (port.moving()) port.stop();
}
} // namespace

Result Wire() {
    wired = VerifyNative(Checks);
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
    walk.Cancel();
    releasing = true;
    release_frames = 0;
}
Result WalkTo(const std::array<float, 3> &position) {
    if (!Holding()) return Result::NotReady;
    Cell to;
    reinterpret_cast<Field_WorldToCellXZ_t>(Field_WorldToCellXZ_addr)(&to.x, &to.y, position.data());
    if (to.x < 0 || to.y < 0 || to.x > 127 || to.y > 127) return Result::Failed; // 行き先の欄は符号付き 8 ビット
    reported = Walk::State::Idle;
    walk.Begin(to);
    return Result::Ok;
}
Event Step() {
    if (!actor) return Event::None;
    if (!Alive() || !Ours()) { // 差し替えはもう無いので、何も書き戻さない
        const bool wanted = !releasing;
        Forget();
        return wanted ? Event::Lost : Event::None;
    }
    if (releasing) {
        if (++release_frames > ReleaseWait) { Restore(); Forget(); }
        return Event::None;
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
    if (Alive() && Ours()) Restore();
    Forget();
    wired = false;
}
} // namespace gohan::game::villager
#endif
