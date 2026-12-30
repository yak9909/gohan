#include "game/drop.hpp"
#include "game/drop_rules.hpp"
#include "game/field_items.hpp"
#include "game/field_share.hpp"
#include "game/hook_batch.hpp"
#include "core/trace.hpp"
#include "game/player.hpp"
#include <CTRPluginFramework.hpp>
#include "core/sync.hpp"

namespace gohan::game::drop {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
template <class T> T &At(std::uintptr_t base, std::uintptr_t offset = 0) { return *reinterpret_cast<T *>(base + offset); }

constexpr std::uintptr_t PlantItem = 0x00595FEC, DropItem = 0x00596084, DropKindWord = 0x00596178, RequestPlace = 0x0059E5B4, Poll = 0x00596C84;
constexpr std::uintptr_t FindActive = 0x0059FAF4, FindRecord = 0x005A0318, ApplyRecord = 0x005A16B0, CancelRecord = 0x005A166C, Lock = 0x0059FCFC;
constexpr std::uintptr_t Confirm = 0x00596BA4, ConfirmBury = 0x005991C0, PlayBury = 0x005C24A8, ToPlanted = 0x00767200;
constexpr std::uintptr_t CanApply = 0x0059F830, InitRecord = 0x0059FA6C, FillRecord = 0x0059EBE8, Dispatch = 0x0059E8F8, Unlock = 0x0059FBB0, IsHost = 0x0030B82C;
constexpr std::uintptr_t SendPacket = 0x00623F80, CanStand = 0x0051BA60; // CanStand: 物・建物・水・崖が無く、人が立てるマスか
constexpr std::uintptr_t StartRecord = 0x005A0C2C, BreakRock = 0x005A155C, RockThrow = 0x005A1640, HoleClosed = 0x005956B8, CloseHole = 0x005A0FC0, ShrinkAt = 0x005996F8;
constexpr std::uintptr_t BackToIdle = 0x0067BC44, LookPockets = 0x0065945C, MenuKind = 0x00316E7C;
constexpr std::uintptr_t Records = 0x009AE244;
constexpr unsigned RecordCount = 32, RecordStride = 22, RecordItem = 4, RecordShow = 8, RecordFlags = 12, RecordPlayer = 13, RecordX = 14, RecordY = 15, RecordKind = 16, RecordState = 17;
constexpr unsigned ActorPosition = 0x14, ActorAngle = 0x2E, ActorFlags = 0x171, ActorState = 0x1A9, ActorPacket = 2236;
constexpr unsigned SaveHeldTool = 38;
constexpr unsigned Outdoor = 4, KindPockets = 7, Everyone = 4;
constexpr int RoomHere = 165, PacketPlace = 58;
constexpr int GameKind = 0x0A, HandleOnly = 0x10; // 0x10: 頼みの枠だけを取り、すぐ「通った」になる種別
constexpr CodeCheck Checks[] = {
    {Poll, 32, 0xA2BF4D55}, {RequestPlace, 32, 0x3499F201}, {FindActive, 32, 0xFA4B8961}, {FindRecord, 32, 0x8FFB5D51},
    {ApplyRecord, 32, 0xCD8BBCE6}, {CancelRecord, 32, 0x85D3E93A},{Lock, 32, 0x23B7B5A2}, {Confirm, 32, 0xDDBE8968}, {ConfirmBury, 32, 0xAEAF6644},
    {ToPlanted, 32, 0x5DEF5289}, {SendPacket, 32, 0x40031BBE}, {ShrinkAt, 32, 0x4AB63315}, {CanStand, 32, 0xCD4860E9},
    {BackToIdle, 32, 0x530E21F7}, {LookPockets, 32, 0x4E7A73D7}, {Actor_SetState_addr, 32, 0xA5AC23C1},
    {Player_CopyStatePacketForEdit_addr, 32, 0xE8D290FF}, {vc_SENDPACKETFUNC_addr, 32, 0x42949E42},
    {Item_GetFieldObjDef_addr, 32, 0xBE22452C}, {0x005992D4, 32, 0x1AC41510}, // モデルがあるかを調べる
    {CanApply, 32, 0xCA406385}, {InitRecord, 32, 0xCCA80C00}, {FillRecord, 32, 0x5D2F77FB}, {Dispatch, 32, 0xB46BB94F}, {Unlock, 32, 0xFD8BF318}, {IsHost, 32, 0x5A104E01},
    {Field_SetItemAt_addr, 32, 0x57B2C4B1}, {Field_MarkDirty_addr, 32, 0x4B1B7E54},
};
bool ready = false;
Method method = Method::Game;
Anim anim = Anim::None;
bool unlimited = false;
core::SpinMutex flags_mutex;
int item_flags = NoFlags, last_flags = NoFlags;

// マスの値・頼みの枠の品など、別の型で持っている同じ 4 バイトを品にする。
template <class T> ItemWord ToItem(const T &word) {
    static_assert(sizeof(T) == sizeof(std::uint32_t));
    std::uint32_t value;
    std::memcpy(&value, &word, sizeof(value));
    return {std::uint16_t(value), std::uint16_t(value >> 16)};
}
std::uintptr_t Actor() { return reinterpret_cast<std::uintptr_t>(player::LocalActor()); }
int Room() { return CALL(Room_GetCurrentId)(); }
bool IsOutdoor() { return CALL(Room_HasFlags)(Outdoor, Room()) && At<const std::uint32_t>(g_FgobjProc_addr); }
bool Shared() { return reinterpret_cast<int (*)()>(Net_IsMultiplayer_addr)() != 0; }
unsigned Self() { return unsigned(CALL(vc_A_GETONLINEPLAYERINDEX)()); }
const std::uint8_t *RecordAt(Cell cell) {
    const int index = reinterpret_cast<int (*)(int, int, int)>(FindRecord)(cell.x, cell.y, Room());
    return index < 0 ? nullptr : reinterpret_cast<const std::uint8_t *>(Records + RecordStride * unsigned(index));
}
unsigned RecordsLeft() {
    unsigned left = 0;
    for (unsigned i = 0; i < RecordCount; ++i) left += !At<const std::uint8_t>(Records + RecordStride * i, RecordState);
    return left;
}
bool Busy(Cell cell) { return RecordAt(cell) || reinterpret_cast<int (*)(int, int, int)>(FindActive)(cell.x, cell.y, RoomHere) != -1; }

// 粒の仕組み [0x951320]+4: 粒の組の空きの数と、粒の表（292 バイトずつ。+276 が 0 なら空き）。
constexpr std::uintptr_t ParticleRoot = 0x00951320, ThingSlots = 0x0098447C, TreeSlots = 0x00984D14, SceneLists = 0x009C30B0;
constexpr unsigned FreeEmitters = 2156, ParticleTable = 1060, ParticleCount = 2116, ParticleStride = 292, ParticleUsed = 276;
constexpr unsigned ThingCount = 550, TreeCount = 20, SceneListStride = 20, SceneListBytes = 8, SceneListRoom = 0x96000;
Budget Left() {
    Budget room;
    const auto root = At<const std::uintptr_t>(ParticleRoot);
    const auto system = root ? At<const std::uintptr_t>(root, 4) : 0;
    if (!system) return room; // 空きが分からない間は始めない
    room.emitters = At<const std::uint32_t>(system, FreeEmitters);
    const auto table = At<const std::uintptr_t>(system, ParticleTable);
    const auto count = At<const std::uint32_t>(system, ParticleCount);
    for (unsigned i = 0; table && i < count; ++i) room.particles += !At<const std::uint32_t>(table, ParticleStride * i + ParticleUsed);
    for (unsigned i = 0; i < TreeCount; ++i) room.trees += At<const std::uint32_t>(TreeSlots, 4 * i) != 0;
    for (unsigned i = 0; i < ThingCount; ++i) room.things += At<const std::uint32_t>(ThingSlots, 4 * i) != 0;
    const auto used = [](unsigned face) { return At<const std::uint32_t>(SceneLists, SceneListStride * face + SceneListBytes); };
    const auto most = used(0) > used(1) ? used(0) : used(1);
    room.commands = most < SceneListRoom ? SceneListRoom - most : 0;
    return room;
}

// 「埋める」の記録を作ると、ゲームが自分に埋める動きをさせ、その動きが確定させる。「方法に合わせる」の時だけ動かす。
// 動かさない時は、品が穴へ着く頃（15 フレーム）に gohan が確定させる。
struct Buried { Cell cell; unsigned wait; bool quiet; };
constexpr unsigned BuryLanded = 17, BuryLimit = 30;
Buried buried[RecordCount]{};
bool quiet_bury = false;
void WatchBury(Cell cell, bool quiet) {
    Buried *free = nullptr;
    for (auto &one : buried) {
        if (one.wait && one.cell.x == cell.x && one.cell.y == cell.y) { free = &one; break; }
        if (!one.wait && !free) free = &one;
    }
    if (free) *free = {cell, quiet ? BuryLanded : BuryLimit, quiet};
}
__attribute__((noinline)) int OnPlayBury(int x, int y, int pockets, const ItemWord *item) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    return quiet_bury ? 0 : context.OriginalFunction<int>(x, y, pockets, item);
}

ItemWord ItemOf(const std::uint8_t *record, unsigned offset) {
    ItemWord item;
    std::memcpy(&item, record + offset, sizeof(item));
    return item;
}
// 空を置く記録の後始末。ふつうは、置く物の絵が消える時にゲームが記録を終わらせる。空には絵が無いので、gohan が終わらせる。
struct Ending { Cell cell; unsigned wait; };
Ending endings[RecordCount]{};
void EndLater(Cell cell, unsigned frames) {
    Ending *free = nullptr;
    for (auto &one : endings) {
        if (one.wait && one.cell.x == cell.x && one.cell.y == cell.y) { free = &one; break; }
        if (!one.wait && !free) free = &one;
    }
    if (free) *free = {cell, frames};
}
void StepEndings() {
    for (auto &one : endings)
        if (one.wait && --one.wait == 0)
            if (const auto *record = RecordAt(one.cell); record && IsEmpty(ItemOf(record, RecordItem)))
                reinterpret_cast<int (*)(int, int, int)>(CancelRecord)(one.cell.x, one.cell.y, Room());
}
Cell CellOf(const std::uint8_t *record) { return {record[RecordX], record[RecordY]}; }
// 記録ができた時に、自分で始まる種別（落とす・埋める・植える・はる）。相手から届いた記録もここを通る。
__attribute__((noinline)) int OnStartRecord(std::uint8_t *record) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const auto kind = record[RecordKind];
    const bool throws = kind == 0x0A || kind == 0x22 || kind == 0x0B, grows = kind == 0x0C || kind == 0x0D;
    if (!ready || record[RecordState] != 1 || !IsOutdoor() || (!throws && !grows) || !IsEmpty(ItemOf(record, throws ? RecordShow : RecordItem)))
        return context.OriginalFunction<int>(record);
    record[RecordState] = 2;
    if (kind != 0x0B) EndLater(CellOf(record), 2);
    else if (record[RecordPlayer] == Self() && !quiet_bury) {
        alignas(4) const ItemWord show = ItemOf(record, RecordShow);
        reinterpret_cast<int (*)(int, int, int, const ItemWord *)>(PlayBury)(record[RecordX], record[RecordY],
            reinterpret_cast<int (*)(unsigned, int)>(MenuKind)(KindPockets, 0), &show);
    }
    return 2;
}
// 岩が砕けた後、品が飛び出す。空なら、破片だけにする（飛び出させる 1 語を、その間だけ止める）。
const PatchWord rock_words[] = {{RockThrow, 0xE320F000, 0xB637C91F}};
PatchSet rock_patch(NativePatchMemory(), rock_words);
__attribute__((noinline)) int OnBreakRock(const std::uint8_t *record) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (!ready || !IsEmpty(ItemOf(record, RecordItem))) return context.OriginalFunction<int>(record);
    const Cell cell = CellOf(record);
    if (rock_patch.Set(true) == Result::Ok) context.OriginalFunction<int>(record);
    rock_patch.Set(false);
    EndLater(cell, 2);
    return 1;
}
// 「埋める」の穴が閉じた後、品が出る。空なら出さない。
__attribute__((noinline)) int OnHoleClosed(int x, int y) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (const auto *record = ready ? RecordAt({x, y}) : nullptr; record && record[RecordKind] == 0x0B && IsEmpty(ItemOf(record, RecordItem))) {
        EndLater({x, y}, 2);
        return 1;
    }
    return context.OriginalFunction<int>(x, y);
}
// 「足で埋める」: ゲームは、木や花などのほかは、いつも穴の絵を縮ませる。マスに品があれば、その品の絵を縮ませる。
__attribute__((noinline)) int OnCloseHole(std::uint8_t *record, int way, int look) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    alignas(4) const ItemWord from = ItemOf(record, 0);
    if (!ready || record[RecordKind] != InfoOf(Method::Foot).kind || (from.id & 0x7FFF) <= 0xFD || IsEmpty(from) || !IsOutdoor() || !field_items::HasModel(from.id))
        return context.OriginalFunction<int>(record, way, look);
    const Cell cell = CellOf(record);
    if (!reinterpret_cast<int (*)(const ItemWord *, int, int, int, int)>(ShrinkAt)(&from, cell.x, cell.y, way ? 2 : 0, look)) return 0;
    alignas(4) const ItemWord empty;
    reinterpret_cast<void *(*)(int, int, int, int, const ItemWord *)>(Field_SetItemAt_addr)(cell.x, cell.y, record[RecordFlags] & 1, Room(), &empty);
    reinterpret_cast<void (*)(int, int, int, int)>(Field_MarkDirty_addr)(cell.x, cell.y, 0, 0);
    return 1;
}
// 木が倒れた後に残る物が空だと、ゲームは代わりの花を出す。演出の間だけの物なので、地面の下へ沈めて見せない。
void HideStump() {
    constexpr unsigned Actors = 13720, ActorNext = 8, ActorX = 40, ActorY = 44, ActorHeight = 68;
    constexpr std::uintptr_t Timer = 0x00901F4C;
    const auto scene = At<const std::uintptr_t>(g_FgobjProc_addr);
    for (unsigned i = 0; scene && i < RecordCount; ++i) {
        const auto *record = reinterpret_cast<const std::uint8_t *>(Records + RecordStride * i);
        if (!record[RecordState] || record[RecordKind] != InfoOf(Method::Chop).kind || !IsEmpty(ItemOf(record, RecordItem))) continue;
        for (auto one = At<const std::uintptr_t>(scene, Actors); one; one = At<const std::uintptr_t>(one, ActorNext))
            if (At<const std::uintptr_t>(one) == Timer && At<const int>(one, ActorX) == record[RecordX] && At<const int>(one, ActorY) == record[RecordY])
                At<float>(one, ActorHeight) = -4096.0f;
    }
}

Cell Own() {
    unsigned x, y;
    return player::WorldGrid(x, y) ? Cell{int(x), int(y)} : Cell{-1, -1};
}
bool OverlapOn();
bool LaterTarget(Cell cell);
// 「木から落とす」: 自分の近くで、これから置くマスの邪魔にならない所に木を出す。同じくらいなら、置くマスに近い方。
bool Prepare(Job &job) {
    if (job.method != Method::FromTree) return true;
    const auto own = Own();
    int best = 1 << 16;
    for (int i = 0; i < villager::CellsWithin(TreeRings); ++i) {
        const auto tree = villager::Nearby(own, i);
        const int dx = tree.x > job.cell.x ? tree.x - job.cell.x : job.cell.x - tree.x, dy = tree.y > job.cell.y ? tree.y - job.cell.y : job.cell.y - tree.y;
        const int far = dx > dy ? dx : dy;
        std::uint32_t now = ItemWord{}.id;
        if (!FallTo(tree, job.cell) || (job.room == 0 && !field_items::Read(tree.x, tree.y, now))) continue;
        const bool empty = (now & 0x7FFF) == ItemWord{}.id, feet = i < villager::CellsWithin(1) && (empty || OverlapOn());
        if (TreeCost(false, feet, empty) * 8 + far >= best) continue; // 時間のかかる判定の前に、見込みの無い所を外す
        // 自分のマスのほかは、品のあるマスか、人が立てるマスだけ。木や花・岩・水・崖・建物の所には出さない。
        if (i && (empty ? !reinterpret_cast<int (*)(int, int)>(CanStand)(tree.x, tree.y) : (now & 0x7FFF) <= 0xFD)) continue;
        if (Busy(tree)) continue;
        const int cost = TreeCost(LaterTarget(tree), feet, empty) * 8 + far;
        if (cost >= best) continue;
        best = cost;
        job.tree = tree;
    }
    return best != 1 << 16;
}
// 木の側の記録。終わると、そのマスに元からあった物を書き戻す。確定させると、木が揺れて、show が置くマスへ落ちる。
void BeginTree(const Job &job, const ItemWord &show, int room) {
    alignas(4) ItemWord under;
    if (std::uint32_t now; job.room == 0 && field_items::Read(job.tree.x, job.tree.y, now)) under = ToItem(now);
    const std::uint8_t flags = FlagDropsItem | (job.cell.x > job.tree.x ? FlagSide : 0);
    alignas(4) const PlaceNotice notice = MakeTreeNotice(under, show, flags, IsEmpty(job.item) ? std::uint8_t(0) : FallTo(job.tree, job.cell), Self(), std::uint8_t(room), job.tree);
    if (Shared()) reinterpret_cast<int (*)(int, unsigned, const void *, unsigned)>(SendPacket)(PacketPlace, Everyone, &notice, sizeof(notice));
    else reinterpret_cast<int (*)(int, int, int, int, int)>(Lock)(KindShake, job.tree.x, job.tree.y, room, 1);
    reinterpret_cast<int (*)(int, int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, const void *)>(ApplyRecord)(
        KindShake, int(Self()), &notice.from, &notice.to, &notice.show, job.tree.x, job.tree.y, room, flags, notice.unused);
}

unsigned runner_waiting();
// 記録は、ホストに頼まずに、自分の側と相手の側へ同じ物を作る。頼むと、マスに木が無いのに木を切る、などが断られる。
// 相手へは、この後の状態の知らせと同じ道で送るので、順番は入れ替わらない。
bool Begin(const Job &job) {
    const auto &info = InfoOf(job.method);
    alignas(4) ItemWord from, to = job.item, show = job.item;
    if (std::uint32_t now; job.room == 0) { // 読めるのは村の表だけ。島などでは、足元の空いたマスにしか置かない
        if (!field_items::Read(job.cell.x, job.cell.y, now)) return false;
        from = ToItem(now);
    }
    const ItemWord before = from;
    if (info.tree) from = {Tree, 0};
    // 「埋める」は演出だけ。埋まっている印などは、品のフラグを指定した時にだけ付く。
    if (job.method == Method::Plant && !IsEmpty(job.item)) {
        alignas(4) ItemWord planted;
        if (reinterpret_cast<int (*)(const ItemWord *, ItemWord *)>(ToPlanted)(&job.item, &planted))
            to = job.explicit_flags ? ApplyFlags(planted, job.item.flags) : planted;
    }
    const auto actor = Actor();
    const std::uint8_t flags = info.flags | (info.flags && actor && At<const std::int16_t>(actor, ActorAngle) > 0 ? FlagSide : 0);
    const int room = Room();
    // 止まった時の記録に残す: マス・種別と、その時の置き場の空き。
    const auto left = Left();
    core::trace::Mark("drop", unsigned(job.cell.x) << 24 | unsigned(job.cell.y) << 16 | unsigned(info.kind) << 8 | unsigned(job.anim), job.item.id | runner_waiting() << 16);
    core::trace::Mark("drop room", left.emitters << 16 | left.particles, left.things << 20 | left.commands);
    if (job.method == Method::FromTree) BeginTree(job, show, room);
    if (Shared() && IsEmpty(job.item) && ShowsItem(job.method)) {
        std::uint32_t value;
        std::memcpy(&value, &before, sizeof(value));
        if (job.room == 0 && !IsEmpty(before)) field_share::Erased(job.cell.x, job.cell.y, value);
    } else if (Shared()) {
        alignas(4) const PlaceNotice notice = MakeNotice(job.method, from, to, show, flags, Self(), std::uint8_t(room), job.cell);
        reinterpret_cast<int (*)(int, unsigned, const void *, unsigned)>(SendPacket)(PacketPlace, Everyone, &notice, sizeof(notice));
    } else {
        // 鍵を掛けると、飛んでいる間のマスを、ゲームが次の置き場所に選ばない。通信中の鍵はホストの物なので触らない。
        reinterpret_cast<int (*)(int, int, int, int, int)>(Lock)(info.kind, job.cell.x, job.cell.y, room, 1);
    }
    const bool quiet = job.method == Method::Bury && job.anim != Anim::Match;
    quiet_bury = quiet;
    reinterpret_cast<int (*)(int, int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, const void *)>(ApplyRecord)(
        info.kind, int(Self()), &from, &to, &show, job.cell.x, job.cell.y, room, flags, nullptr);
    quiet_bury = false;
    if (job.method == Method::Bury) WatchBury(job.cell, quiet);
    if (job.method == Method::FromTree && IsEmpty(job.item)) EndLater(job.cell, 45); // 木からは何も落ちない
    return true;
}
void ConfirmAt(Cell cell) { reinterpret_cast<int (*)(int, int, int)>(Confirm)(0, cell.x, cell.y); }
// 「穴から出る」は、抜ける時に、自分の知らせに残っている位置のマスを確定させる。記録の無い、村の角のマスにしておく。
void Detach() {
    const auto actor = Actor();
    if (!actor || At<const std::uint8_t>(actor, ActorState) != StateOf(Anim::Escape)) return;
    auto &current = At<StatePacket>(actor, ActorPacket);
    current.x = current.z = 0;
}
bool Start(Anim which, const Job &job) {
    const auto actor = Actor();
    auto *save = player::LocalSave();
    if (!actor || !save) return false;
    AnimData data{job.Target(), InfoOf(job.method).kind, 0, 0, {}};
    std::memcpy(&data.held, reinterpret_cast<const std::uint8_t *>(save) + SaveHeldTool, sizeof(data.held));
    Detach(); // 「穴から出る」のやり直しなら、前のアニメを抜ける時に、自分のいるマスを確定させない
    std::int16_t at[2];
    CALL(StatePacket_PackXZ)(at, &At<const float>(actor, ActorPosition));
    data.x = at[0]; data.z = at[1];
    const auto *source = CALL(Player_CopyStatePacketForEdit)(reinterpret_cast<void *>(actor));
    if (!source) return false;
    alignas(4) StatePacket packet;
    std::memcpy(&packet, source, sizeof(packet));
    packet.x = data.x; packet.z = data.z;
    FillState(packet, which, data);
    return reinterpret_cast<int (*)(std::uintptr_t, unsigned, const void *, unsigned)>(Actor_SetState_addr)(actor, StateOf(which), &packet, 0) != 0;
}
// 相手の側だけ確定させる: 掘る状態と、今の本当の状態を続けて送る。掘る状態は、抜ける時にも確定させる。
void Tell(Cell cell) {
    const auto actor = Actor();
    if (!actor) return;
    auto &current = At<StatePacket>(actor, ActorPacket);
    std::int16_t at[2]; // 控えの位置は、Detach で消してある事がある
    CALL(StatePacket_PackXZ)(at, &At<const float>(actor, ActorPosition));
    alignas(4) StatePacket dig = current, back = current;
    dig.x = back.x = at[0]; dig.z = back.z = at[1];
    FillState(dig, Anim::ScoopDig, {cell, 0, at[0], at[1], {}});
    dig.room = back.room = std::uint8_t(Room());
    dig.serial = std::uint8_t(current.serial + 1);
    back.serial = current.serial = std::uint8_t(current.serial + 2);
    CALL(vc_SENDPACKETFUNC)(char(Self()), &dig);
    CALL(vc_SENDPACKETFUNC)(char(Self()), &back);
}
// 物を重ねて置く。置くマスを選ぶ時と、頼まれた後の 2 か所で、マスが空かを見ている。両方を外す。
constexpr std::uint32_t AlwaysAllowed = 0x0059FA58; // 種別ごとの判定の表に入れる、いつも通る行き先
const PatchWord overlap_words[] = {{0x00165510, 0xE1A00000, 0xDB4EE75C}, {0x0059F8B0, AlwaysAllowed, 0x446C110A}, {0x0059F8B4, AlwaysAllowed, 0xB447E9AB},
                                   {0x0059F8B8, AlwaysAllowed, 0x446C110A}, {0x0059F8BC, AlwaysAllowed, 0x446C110A}};
PatchSet overlap_patch(NativePatchMemory(), overlap_words);
// マスを直に書き替える前に、そこの記録を終わらせる。書き替えると、ゲームは動いている物を消すが、記録は残してしまう。
bool Settle(Cell cell) {
    const auto *record = RecordAt(cell);
    if (!record || record[RecordPlayer] != Self()) return false;
    reinterpret_cast<int (*)(int, int, int)>(CancelRecord)(cell.x, cell.y, Room());
    return true;
}
void Put(const Job &job) {
    if (job.room == Room()) Settle(job.cell);
    std::uint32_t now, value;
    std::memcpy(&value, &job.item, sizeof(value));
    if (job.room != 0 || !field_items::Read(job.cell.x, job.cell.y, now)) return;
    const bool full = !IsEmpty(ToItem(now));
    if (full && !overlap_patch.IsApplied()) return;
    if (IsEmpty(job.item)) {
        if (full && field_items::Erase(job.cell.x, job.cell.y)) field_share::Erased(job.cell.x, job.cell.y, now);
    } else if (field_items::Put(job.cell.x, job.cell.y, value)) field_share::Placed(job.cell.x, job.cell.y, value);
}
bool PocketsOpen() { return reinterpret_cast<int (*)(unsigned, int)>(MenuKind)(KindPockets, 0) != 0; }
const Port port{
    [] { return field_share::Busy() ? Budget{} : unlimited ? Budget{~0u, ~0u, ~0u, ~0u, ~0u} : Left(); }, RecordsLeft, Prepare, Busy, Begin, ConfirmAt, Start, Tell, Put,
    [] { const auto actor = Actor(); return actor ? At<const std::uint8_t>(actor, ActorState) : std::uint8_t(0); },
    [] { const auto actor = Actor(); return actor && (At<const std::uint8_t>(actor, ActorFlags) & 1); },
    [] { if (const auto actor = Actor()) reinterpret_cast<int (*)(std::uintptr_t, int)>(BackToIdle)(actor, 0); },
    PocketsOpen,
    [] { if (const auto actor = Actor()) reinterpret_cast<int (*)(std::uintptr_t)>(LookPockets)(actor); },
    Own, Detach, Shared,
};
Runner runner(port);
unsigned runner_waiting() { return runner.Waiting(); }
bool OverlapOn() { return overlap_patch.IsApplied(); }
bool LaterTarget(Cell cell) { ItemWord item; return runner.Planned(cell, item); }

// 埋める動きをさせない時と、ゲームが始められなかった時は、誰も確定させず、マスが使えなくなる。gohan が作った記録だけを見て、
// 時間が来たら 1 回だけ確定させる。埋める動きをしている間は、その動きに任せる。
void StepBury() {
    const auto state = port.state();
    const bool burying = state == StateBury || state == StateBuryStart;
    for (auto &one : buried) {
        if (!one.wait) continue;
        if (burying && !one.quiet) { one.wait = BuryLimit; continue; }
        if (one.wait == 1 && Shared() && runner.Animating()) continue; // 相手へ伝えると、相手の側で今のアニメが始めからになる
        if (--one.wait == 0)
            if (const auto *record = RecordAt(one.cell); record && record[RecordState] == 2 && record[RecordKind] == InfoOf(Method::Bury).kind && record[RecordPlayer] == Self()) {
                reinterpret_cast<int (*)(int, int, int)>(ConfirmBury)(0, one.cell.x, one.cell.y);
                if (Shared()) Tell(one.cell);
            }
    }
}

// ゲームの「落とす」。置く所を選び、品を置いた時の番号に直し、置くのを頼む。どこからも同じ関数が呼ばれる。
// 方法かアニメを選んでいる間は、頼む種別を「枠だけを取る」に替える。マスには何も起きず、選んだマスと品が枠に残るので、それを受け取る。
// 呼び手（持ち物の画面）は、枠の番号を受け取り、「通った」になるのを待って品を減らす。
const PatchWord kind_words[] = {{DropKindWord, 0xE3A00000u | HandleOnly, 0xD9FD3053}};
PatchSet kind_patch(NativePatchMemory(), kind_words);
// 通信中に重ねて置く時は、「ふつう」でも自分で記録を作る。ホストに頼むと、マスが空でないので断られる。
bool Changed() { return method != Method::Game || anim != Anim::None || (overlap_patch.IsApplied() && Shared()); }
// プレイヤーの「落とす」「植える」の中で変換した品だけに旗を適用する。
// 元の show ポインタが一致する頼みだけが対象。住民や他の操作の頼みはそのまま通す。
const ItemWord *flag_source = nullptr;
int scoped_flags = NoFlags;
struct FlagScope {
    const ItemWord *old_source = flag_source;
    int old_flags = scoped_flags;
    FlagScope(const ItemWord *item, int flags) { flag_source = item; scoped_flags = flags; }
    ~FlagScope() { flag_source = old_source; scoped_flags = old_flags; }
};
// ホストの返事を待たない。ふつうは、頼みを受けたホストが、置けるかを見て鍵を掛け、頼んだ本人に「行ってよい」と返す。本人が行い、全員へ送る。
// ここでは、ホストの番を自分の側だけで済ませる。相手には、行った記録だけがゲームと同じ形で届く。
// 鍵の知らせは送らない。外す知らせはホストが送るので、届く順番が入れ替わると、相手の側に外れない鍵が残る。
// 自分の側の鍵は、飛んでいる間のマスをゲームが次の置き場所に選ばないようにするためだけの物で、記録が終わったら自分で外す。
bool alone = false;
struct Held { Cell cell; int room = -1; } held[RecordCount]{};
void StepHeld() {
    for (auto &one : held) {
        if (one.room < 0 || (one.room == Room() && RecordAt(one.cell))) continue;
        reinterpret_cast<int (*)(int, int, int, int)>(Unlock)(one.cell.x, one.cell.y, one.room, int(Everyone));
        one.room = -1;
    }
}
bool ActsAlone(int kind) { return alone && ready && GrantsAlone(kind) && Shared() && !reinterpret_cast<int (*)()>(IsHost)(); }
void Grant(DropData &data, int kind) {
    alignas(4) std::uint8_t record[24]{};
    data.DropType = std::uint8_t(kind);
    reinterpret_cast<void *(*)(void *)>(InitRecord)(record);
    reinterpret_cast<int (*)(void *, const DropData *, int)>(FillRecord)(record, &data, 0);
    const Cell cell{data.wX, data.wY};
    const int room = Room();
    Held *place = nullptr;
    for (auto &one : held) if (one.room < 0) { place = &one; break; }
    // 記録の空きは、相手の側の方が少ない事がある。あふれると、ゲームは表の手前を壊すので、余裕を残す。
    const bool free = place && reinterpret_cast<int (*)(const void *)>(CanApply)(record) && reinterpret_cast<int (*)(int, int, int)>(FindActive)(cell.x, cell.y, room) == -1 &&
        !RecordAt(cell) && RecordsLeft() > Runner::Spare && reinterpret_cast<int (*)(int, int, int, int, int)>(Lock)(kind, cell.x, cell.y, room, 0) != -1;
    data.State = free ? 2 : 3; // 2 = 通った、3 = 断られた。呼び手が次に見た時に、枠が空く
    if (!free) return;
    *place = {cell, room};
    record[13] = std::uint8_t((record[13] & ~StageMask) | StageSpread);
    reinterpret_cast<int (*)(void *)>(Dispatch)(record);
}
__attribute__((noinline)) int OnRequest(int kind, const ItemWord *from, const ItemWord *to, const ItemWord *show,
                                      int x, int y, int inside, int a, int b, int c, int d) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    alignas(4) ItemWord placed;
    if (to && OverrideRequest(ready, inside, show && show == flag_source, kind, scoped_flags)) {
        placed = ApplyFlags(*to, scoped_flags);
        to = &placed;
    }
    const bool own = ActsAlone(kind);
    const int slot = context.OriginalFunction<int>(own ? HandleOnly : kind, from, to, show, x, y, inside, a, b, c, d);
    if (own && slot >= 0 && slot < 4) Grant(reinterpret_cast<DropData *>(g_DropDataTable_addr)[slot], kind);
    return slot;
}
__attribute__((noinline)) int OnPlant(const ItemWord *item) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const int flags = Flags();
    const bool specified = ready && item && IsOutdoor() && FlagsSpecified(flags) && !IsEmpty(*item);
    FlagScope scope(specified ? item : nullptr, flags);
    return context.OriginalFunction<int>(item);
}
__attribute__((noinline)) int OnDrop(const ItemWord *item) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (ready && item && !IsEmpty(*item) && IsOutdoor() && !field_items::HasModel(item->id)) return -1; // 置ける所が無い時と同じ返事
    const int flags = Flags();
    const bool specified = ready && item && IsOutdoor() && FlagsSpecified(flags) && !IsEmpty(*item);
    alignas(4) ItemWord changed;
    if (specified) changed = ApplyFlags(*item, flags);
    int slot;
    {
        FlagScope scope(specified ? &changed : nullptr, flags);
        slot = context.OriginalFunction<int>(specified ? &changed : item);
    }
    if (slot < 0 || slot >= 4 || !kind_patch.IsApplied()) return slot;
    auto &data = reinterpret_cast<DropData *>(g_DropDataTable_addr)[slot];
    if (data.DropType != HandleOnly) return slot;
    const bool inside = data.Flags & 1;
    alignas(4) Job job{{data.wX, data.wY}, ToItem(data.ItemToPlace), method, anim, std::uint8_t(Room())};
    if (specified) {
        job.item = ApplyFlags(job.item, flags);
        job.explicit_flags = true;
    }
    if (ready && !inside && IsOutdoor() && Actor() && Allowed(method, job.cell) && runner.Now(job)) return slot;
    // 屋内や、マスの記録が足りない時は、ゲームのまま頼み直す。
    alignas(4) const ItemWord from = ToItem(data.ItemToReplace), show = ToItem(data.ItemToShow), place = job.item;
    data.DropType = 0;
    data.State = 0;
    // 前の品がまだ飛んでいるか、アニメの後に置くのを待っているマス。頼み直すと、前の品が消える。
    if (ItemWord before; IsEmpty(job.item) || Busy(job.cell) || runner.Taken(job.cell) || runner.Planned(job.cell, before)) return -1;
    return reinterpret_cast<int (*)(int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, int, int, int)>(RequestPlace)(
        GameKind, &from, &place, &show, job.cell.x, job.cell.y, inside, 0, 0, 0, 0);
}
const HookSpec hooks[] = {{{DropItem, 32, 0x2EB9A533}, reinterpret_cast<std::uintptr_t>(OnDrop), HookKind::Mitm},
                          {{PlantItem, 32, 0xBF46ECBA}, reinterpret_cast<std::uintptr_t>(OnPlant), HookKind::Mitm},
                          {{RequestPlace, 32, 0x3499F201}, reinterpret_cast<std::uintptr_t>(OnRequest), HookKind::Mitm},
                          {{PlayBury, 32, 0x7DFD1164}, reinterpret_cast<std::uintptr_t>(OnPlayBury), HookKind::Mitm},
                          {{StartRecord, 32, 0xAF9A2825}, reinterpret_cast<std::uintptr_t>(OnStartRecord), HookKind::Mitm},
                          {{BreakRock, 32, 0xED010281}, reinterpret_cast<std::uintptr_t>(OnBreakRock), HookKind::Mitm},
                          {{HoleClosed, 32, 0xE65FD6CF}, reinterpret_cast<std::uintptr_t>(OnHoleClosed), HookKind::Mitm},
                          {{CloseHole, 32, 0x084D032A}, reinterpret_cast<std::uintptr_t>(OnCloseHole), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);

// 「ドロップする」で頼んだ枠。返事を最後まで見ないと、枠が埋まったままになる。
bool mine[4]{};
void StepSlots() {
    for (int i = 0; i < 4; ++i)
        if (mine[i] && reinterpret_cast<int (*)(int)>(Poll)(i) != 1) mine[i] = false;
}
#undef CALL
} // namespace

bool Wire() {
    ready = false;
    if (!VerifyNative(Checks) || batch.Wire() != Result::Ok) return false;
    if (kind_patch.Wire() != Result::Ok || rock_patch.Wire() != Result::Ok) { kind_patch.Shutdown(); batch.Shutdown(); return false; }
    overlap_patch.Wire(); // 使えなければ、重ねて置く項目だけが使えない
    field_share::Wire(); // 照合できなければ、伝えないだけ
    ready = true;
    return true;
}
void Shutdown() {
    field_share::Clear();
    if (ready) runner.Flush();
    ready = false;
    kind_patch.Shutdown(); // 種別を戻してから、受け取る側を外す
    batch.Shutdown();
    rock_patch.Shutdown();
    overlap_patch.Shutdown();
}
void Step() {
    if (!ready) return;
    if (Changed() != kind_patch.IsApplied()) kind_patch.Set(Changed());
    StepSlots();
    field_share::Step();
    StepHeld();
    if (!Actor()) return;
    runner.Step(Room());
    if (!IsOutdoor()) return;
    StepBury();
    StepEndings();
    HideStump();
}
void SetMethod(int value) { method = value >= 0 && value < int(Method::Count) ? Method(value) : Method::Game; }
void SetAnim(int value) { anim = value >= 0 && value < int(Anim::Count) ? Anim(value) : Anim::None; }
void SetFlags(int value) {
    core::LockGuard guard(flags_mutex);
    item_flags = FlagsSpecified(value) ? value : NoFlags;
}
int Flags() {
    // ゲームのスレッドでは設定変更が終わるのを待たない。
    if (flags_mutex.TryLock()) {
        last_flags = item_flags;
        flags_mutex.Unlock();
    }
    return last_flags;
}
void SetUnlimited(bool on) { unlimited = on; }
bool Unlimited() { return unlimited; }
bool SetOverlap(bool on) { return overlap_patch.Set(on) == Result::Ok; }
bool Overlap() { return overlap_patch.IsApplied(); }
bool SetAlone(bool on) { alone = on; return ready; }
bool Alone() { return alone; }
bool UnderTree(int x, int y) {
    const auto *record = ready && Actor() ? RecordAt({x, y}) : nullptr;
    return record && record[RecordKind] == KindShake && ItemOf(record, 0).id == LadenTree;
}
bool Droppable(std::uint16_t item) { return !ready || !IsOutdoor() || IsEmpty({item, 0}) || field_items::HasModel(item); }
bool AtFeet(std::uint16_t item) {
    if (!ready || !Actor() || !IsOutdoor()) return false;
    alignas(4) const ItemWord word{item, 0};
    if (IsEmpty(word) && !kind_patch.IsApplied() && kind_patch.Set(true) != Result::Ok) return false; // 空は、ゲームにそのまま頼むと止まる
    const int slot = reinterpret_cast<int (*)(const ItemWord *)>(DropItem)(&word); // 上の OnDrop を通る
    if (slot < 0 || slot >= 4) return false;
    mine[slot] = true;
    return true;
}
bool Auto(std::uint16_t item, bool rush) { return ready && (rush || !runner.Animating()) && Enough(port.room()) && AtFeet(item); }
bool Place(int x, int y, std::uint16_t item, int flags) {
    if (!ready || method == Method::Game || !Allowed(method, {x, y}) || !Actor() || !IsOutdoor()) return false;
    if (method == Method::FromTree && !WithinReach(Own(), {x, y})) return false; // 遠いマスには落とせない
    if (!IsEmpty({item, 0}) && !field_items::HasModel(item)) return false; // 演出は出せない。演出なしで入れる
    const ItemWord word = ApplyFlags({item, 0}, flags);
    if (ItemWord asked; runner.Planned({x, y}, asked) && asked.id == word.id && asked.flags == word.flags) return true;
    std::uint32_t value;
    if (Planned(x, y, value) && !UnderTree(x, y)) return true;
    Job job{{x, y}, word, method, anim, std::uint8_t(Room())};
    job.explicit_flags = FlagsSpecified(flags);
    return runner.Add(job);
}
bool Planned(int x, int y, std::uint32_t &value) {
    if (!ready || !Actor()) return false;
    ItemWord item;
    if (!runner.Planned({x, y}, item)) {
        const auto *record = RecordAt({x, y});
        if (!record || record[RecordPlayer] != Self()) return false;
        std::memcpy(&item, record + RecordItem, sizeof(item));
    }
    std::memcpy(&value, &item, sizeof(value));
    return true;
}
bool Forget(int x, int y) {
    if (!ready || !Actor()) return false;
    runner.Forget({x, y});
    return Settle({x, y});
}
} // namespace gohan::game::drop
