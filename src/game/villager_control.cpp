#include "game/villager_control.hpp"
#ifdef GOHAN_DEV
#include "game/clock.hpp"
#include "game/drop_rules.hpp"
#include "game/field_items.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/pocket_screen.hpp"
#include "game/pocket_trash.hpp"
#include "game/villager_chop.hpp"
#include "game/villager_dig.hpp"
#include "game/villager_drop.hpp"
#include "game/villager_match.hpp"
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cmath>
#include <cmath>
#include <cstdlib>
#include <cstring>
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
constexpr std::uint32_t RouteFirst = 0x04, RouteEnd = 0x08, RouteLeft = 0x94, RouteStep = 0x1964, RouteWide = 0x1978; // Route の中。RouteLeft: 長い経路の、今の区切りの残り
constexpr std::uint8_t PurposeNone = 5;
// 制御: 住民、ふるまいの表、その番号。
constexpr std::uint32_t ControlActor = 0x1960, ControlRow = 0x1970, ControlKind = 0x1975;
// 屋外のモジュール（読み込む場所は毎回変わる）の先頭からの位置。
constexpr std::uint32_t VillagerVtable = 0x98138, VillagerDtor = 0x79918, NormalRow = 0x8DFF4, NormalStep = 0x69C64;
constexpr std::uint32_t ChangeKind = 0x4109C, MakeRoute = 0x3E100, PeekRoute = 0x3E9D0, TakeRoute = 0x3EC88, RunRow = 0x40F30;
// 花を植えるふるまい: 目標を向く始めの処理と、向き終わったら考える動作を始めて 90 フレームの待ちを入れる段。
constexpr std::uint32_t PlantBegin = 0x70590, PlantThink = 0x706FC;
constexpr std::uint32_t ControlGoal = 0x1964, ControlWait = 0x1978, ControlStage = 0x19A4; // 目標の座標、毎フレーム 1 減る待ち、段の番号
constexpr int PlantAfter = 30; // 植えた後の待ち
constexpr std::uint32_t HomePosition = 0x407D0; // その住民の家の扉の位置。後ろの引数が 1 なら、手前のマス
struct Word { std::uint32_t offset, value; };
constexpr Word ModuleWords[] = {{ChangeKind, 0xE3510033}, {MakeRoute, 0xE92D45F0}, {PeekRoute, 0xE59F10F4}, {TakeRoute, 0xE59F2094},
                                {NormalStep, 0xE92D4FF0}, {HomePosition, 0xE92D4070}, {0x41330, 0xE92D41F0}, {0x41030, 0xE92D4010}, {0x6C6B8, 0xE92D4038}, {0x725C8, 0xE92D4FF0}, {PlantBegin, 0xE92D40F0}, {PlantThink, 0xE2801A01}, {RunRow, 0xE2801B06}, {RunRow + 0xAC, 0xE7912000}, {RunRow + 0xF4, 0xE12FFF11}};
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
alignas(4) constexpr std::uint16_t Axe[2] = {0x334D, 0}, Scoop[2] = {0x3359, 0}, Can[2] = {0x335D, 0};
constexpr int AxeSwing = 0x5D, AxeHit = 0x5F, ChopRange = 16, MapCells = 128;
constexpr float AxeHitFrame = 9.0f, AnimBlend = 6.0f; // 当たるコマは、プレイヤーのオノと同じ
constexpr std::uint32_t AxeHitSound = 0x010005C3;
constexpr std::uint8_t FlagFelled = 0x20;

// 居場所を変える。仮想表の「位置を移す」関数、家の中のふるまい、扉の順番待ちの印、住民のセーブの中の居場所の欄。
constexpr std::uint32_t MoveSlot = 0xB8, MoveTo = 0x792CC, DoorWait = 0x19A4, SaveData = 0x1028, Place = 0x250F;
constexpr std::uint8_t KindAway = 1, KindHome = 4, PlaceHome = 2, PlaceHomeLate = 23, PlaceComeOut = 4;
constexpr unsigned MaxOutside = 5, ComeOutWait = 900;

// 掘り起こす。動き・コマ・音は、プレイヤーがスコップで掘る時と同じ。
constexpr std::uintptr_t ItemKind = 0x002FCCD4, GroundKind = 0x006C4D0C, Particle = 0x00207AD0, ParticleScale = 0x00ADF870;
constexpr std::uintptr_t HandPosition = 0x00709F84, ShowItem = 0x00599ED0, Unbury = 0x006B8FDC, ToolOf = 0x007662D8, ToolPoint = 0x0076DA94;
constexpr std::uint32_t ToolModelSlot = 0xFC, SceneObjects = 0x3598; // 道具を持つ模型を返す仮想関数 / 野外の物の一覧の先頭
constexpr std::uint32_t UprootedObject = 0x00901EBC, UprootedAnimated = 0x0090207C; // 引き抜かれて飛ぶ物の 2 種類
constexpr CodeCheck DigChecks[] = {{ItemKind, 32, 0x5B0668C2}, {GroundKind, 32, 0x34D6B201}, {Particle, 32, 0x6032E693}, {Field_TileToWorld_addr, 32, 0xC72B4A52},
                                   {HandPosition, 32, 0x1D390419}, {ShowItem, 32, 0xA3CE77AB}, {Unbury, 32, 0xBE0FB6D7}, {ToolOf, 32, 0x955B0777}, {ToolPoint, 32, 0xECBD7A08}};
constexpr int KindUnbury = 0x14, KindUproot = 0x1B; // マスの記録の種別: 埋まった品を掘り出す / 木や低木を根ごと掘り起こす
constexpr std::uint16_t HoleItem = 0x009E, BuriedFlag = 0x8000;
constexpr int ScoopSwing = 0x47, ScoopUproot = 0x4C, ScoopLift = 0x4D, ScoopStow = 0x4E;
constexpr float UprootFrame = 30.0f, UnburyFrame = 15.0f, LiftFrame = 35.0f, StowFrame = 9.0f, DigInFrame = 7.0f, UnburyDirtFrame = 5.0f, RootFrame = 16.0f, UprootDirtFrame = 25.0f;
constexpr std::uint32_t DigInSound = 0x01000619, DigOutSound = 0x0100061A, DigItemSound = 0x0100061B, StowSound = 0x01000557, GrowSound = 0x0100062E;
constexpr int Sand = 22;                  // 地面の種類: 砂。土とは散る粒が違う
constexpr std::uint32_t HandBone = 0xA4;  // Model の中: 手の骨の番号
constexpr std::uint32_t Rotation = 0x2E, RotationTarget = 0x3A;

// 種や苗から育てて見せる。動き・コマ・音は、プレイヤーがスコップで穴を掘って埋める時と、住民が花に水をやる時と同じ。
constexpr std::uintptr_t TossHole = 0x0059AFD8, CloseHole = 0x005996F8, GroundClass = 0x00300A84, StopEffect = 0x002E67D4;
constexpr CodeCheck GrowChecks[] = {{TossHole, 32, 0x391EDAA7}, {CloseHole, 32, 0x4AB63315}, {GroundClass, 32, 0x1205427A}, {StopEffect, 32, 0x6CD85366}};
constexpr std::uint32_t WaterBegin = 0x6C6B8, WaterStep = 0x725C8; // 屋外のモジュールの中: 花に水をやるふるまいの、始めと途中の段
constexpr int KindDig = 0x13, ScoopDig = 0x49, ScoopBury = 0x4F, Think = 0x1A;
constexpr float DigFrame = 10.0f, DigDirtFrame = 5.0f, CloseFrame = 1.0f, BuryDirtFrame = 4.0f, BurySoundFrame = 10.0f, BuryEndFrame = 33.0f;
constexpr std::uint32_t BurySound = 0x0100061C, BuryEndSound = 0x0100061D;
constexpr std::uint32_t WaterHandle = 0x0C; // Control の中: じょうろの水の演出 {物, 通し番号}

// 家に帰す。普段の帰り方と同じで、家の前で扉の順番を頼み、「家に入る」ふるまいへ移す。
constexpr std::uintptr_t SetPlace = 0x00113A14, AddTime = 0x0030A544, ToStamp = 0x00312778, HouseLight = 0x00697530, TellPlace = 0x007D0930;
constexpr std::uintptr_t TidyHome = 0x005B761C, NearHouse = 0x006DD6B4, AskDoor = 0x00577E90, HousesStep = 0x0094A6BC, Houses = 0x0094A6C0;
// TidyHome: もらった家具などを部屋の家具と入れ替える。家を出る時にゲームが行う（親機の時だけ働く）。
constexpr std::uintptr_t Thumb = 1;         // SetPlace は Thumb の関数なので、呼ぶ時に足す
constexpr std::uint32_t HomeUntil = 0x08BE; // 住民のセーブの中: この時刻までは、昼でも家から出ない
constexpr CodeCheck HomeChecks[] = {{SetPlace, 32, 0x213D282D}, {AddTime, 32, 0xF7057518}, {ToStamp, 32, 0x19B270D9}, {HouseLight, 32, 0xA59AB203},
                                    {TellPlace, 32, 0x4BCED8B5}, {TidyHome, 32, 0xFB1AB279}, {NearHouse, 32, 0x68FABC21}, {AskDoor, 32, 0xE0DFECA9}};
constexpr std::uint32_t GoalData = 0x4640; // 住民の中: 行き先の欄の始まり
constexpr std::uint8_t PurposeEmpty = 6;   // 行き先の欄を作り直した時の値
constexpr std::uint8_t KindEnter = 3, HousesReady = 255, NoticeHome = 1, NoticeOut = 2;
constexpr std::uint32_t PlanNext = 0x41330, StopTalk = 0x41030; // 屋外のモジュールの中: 次のふるまいを選ぶ / 話しかけを片付ける
constexpr int StayMinutes = 60;
constexpr unsigned DoorWaitLimit = 300; // 扉の順番が空くのを待つフレーム数

// 通信。住民は 1 人ずつ担当のゲーム機が決まっていて、担当の側が始めた動作だけが相手へ伝わる。
constexpr std::uintptr_t RoomLeader = 0x00619D70; // 今いる場所の「主」か。普段の住民は、主の側だけが動かす
constexpr std::uintptr_t Authority = 0x00751B64, SendHeld = 0x007D070C, SendPacket = 0x00623F80;
constexpr std::uint32_t Shared = 0xAA0, SharedState = 5, Number = 0x1030; // Shared は送る領域。その +5 の上位 2 ビットが 0 でない間は、会話などで貸し出し中
constexpr CodeCheck NetChecks[] = {{RoomLeader, 32, 0x8B254055}, {Authority, 32, 0x9DC275F4}, {SendHeld, 32, 0xB03321B0}, {SendPacket, 32, 0x40031BBE},
                                   {vc_A_GETONLINEPLAYERINDEX_addr, 32, 0xFA9AE976}, {Net_IsMultiplayer_addr, 32, 0xA9BCCFFA}};
constexpr int PacketPlace = 58, PacketErase = 0x47;
constexpr unsigned Everyone = 4;
// 進行中のマスの記録（22 バイトの 32 件）。
constexpr std::uintptr_t FindActive = 0x0059FAF4, FindRecord = 0x005A0318, ApplyRecord = 0x005A16B0, CancelRecord = 0x005A166C;
constexpr std::uintptr_t ResolveTree = 0x00597148, ToStump = 0x005962B4, Records = 0x009AE244;
constexpr unsigned RecordCount = 32, RecordStride = 22, RecordFlags = 12, RecordKind = 16, RecordState = 17;
constexpr int KindAxe = 0x0E, RoomHere = 165;
constexpr std::uintptr_t ActingPlayer = 0x005C3154; // 同じ場所にいるプレイヤーの実体。いなければ 0
constexpr CodeCheck ShareChecks[] = {{ActingPlayer, 32, 0xE0281AA2}, {FindActive, 32, 0xFA4B8961}, {FindRecord, 32, 0x8FFB5D51}, {ApplyRecord, 32, 0xCD8BBCE6},
                                     {CancelRecord, 32, 0x85D3E93A}, {Field_MarkDirty_addr, 32, 0x4B1B7E54},
                                     {ResolveTree, 32, 0xA0C0161A}, {ToStump, 32, 0xC85248F2}};

// 品を置く。頼むのはプレイヤーが落とす時と同じ関数で、置けるかの判断と相手への知らせはゲームが行う。
constexpr std::uintptr_t PlaceItem = 0x0059E5B4, FindTarget = 0x005979E4, CanPlace = 0x00165448, CanPlaceItem = 0x0026FDA8, ToPlanted = 0x00767200;
constexpr std::uintptr_t GrowEffect = 0x0059A038, ThrowEffect = 0x0059A4A0, PlaceSelected = 0x0019AD30, PlantSelected = 0x0019ACA4;
constexpr std::uintptr_t ClearGaze = 0x0024FA70; // 目標を見るのをやめる
constexpr CodeCheck DropChecks[] = {{PlaceItem, 32, 0x3499F201}, {FindTarget, 32, 0x89A9E60C}, {CanPlace, 32, 0xBA74A800},
                                    {CanPlaceItem, 32, 0x6EDC40BA}, {ToPlanted, 32, 0x5DEF5289}, {ThrowEffect, 32, 0x70A70B00}, {ClearGaze, 32, 0x6F29A071}};
constexpr std::uintptr_t SoundSource = 0x005BFAD4; // 置いた時の音を鳴らすプレイヤーの音源を返す
constexpr float HandHeight = 20.0f;
constexpr std::uint32_t DropSound = 0x01000556, IconSound = 0x01000402;
constexpr std::uint16_t Firework = 0x339F, PlacedFirework = 0x33A0;
constexpr unsigned OutdoorRoom = 4, PocketSlots = 16;

// ゲームのふるまいの表 1 行と同じ形。始めの 2 組は使わず、毎フレームの関数だけを置く。
struct Row { std::uint32_t begin[4]; void (*step)(std::uintptr_t control); std::uint32_t adjust; };
static_assert(sizeof(Row) == 24);
void Drive(std::uintptr_t control);
const Row own_row{{}, Drive, 0};

// planned: PlaceFor で預かった品。unwanted: 置いている途中で取りやめになった。
struct Job { ItemWord item, show; std::uint8_t kind = 0; Cell want; Growth growth; bool planned = false, unwanted = false; };
// 順番待ちの仕事。Spot は、木や掘る物を探す時の「プレイヤーの所」。頼んだ時の場所を使う。
enum class Work : std::uint8_t { Walk, Chop, Dig };
struct Spot { bool known = false; Cell at; };
// to: 歩く先か、受け持つ木や掘る物（chosen の時）。
struct Order { Work work = Work::Walk; Cell to; Spot spot; bool chosen = false; };
constexpr unsigned MaxOrders = 16;
constexpr unsigned MaxUnits = 10, MaxJobs = 8, NoNumber = 0xFF;
// 預かっている住民 1 人。
struct Unit {
    std::uintptr_t actor = 0, module = 0;
    std::uint32_t id = 0;
    bool kept = false;                                         // 「止める」で預かった。仕事が無くても放さない
    bool walking = false, chopping = false, keeping = false;   // 頼まれた歩き・木 1 本・切り続ける、の結果待ち
    bool planting = false; // 植える時の音を、住民の所で鳴らす
    bool dropping = false, throwing = false, settled = false, releasing = false; // settled: 置くと頼めた
    bool digging = false;          // 掘り起こす、の結果待ち
    const std::uint16_t *tool = Axe; // 持ち替える道具
    ItemWord found;                // 掘り出した品
    const std::uint16_t *told_tool = nullptr; // 相手へ知らせた道具
    bool homing = false, away = false; // 家に帰している。away: 遠くにいて、見えない簡単な動きをしている
    unsigned door_wait = 0;
    unsigned release_frames = 0;
    Walk walk;
    Chop chop;
    Dig dig;
    Drop drop;
    std::uint32_t held_source = 0; // 差し替える前に HeldSource が指していた所。0 なら差し替えていない
    unsigned told = NoNumber;      // オノを持ったと相手へ知らせた住民の番号
    ItemWord own_item;             // その前の持ち物
    Job jobs[MaxJobs];
    unsigned first = 0, count = 0;
    Order orders[MaxOrders];
    unsigned order_first = 0, order_count = 0;
    Spot spot;           // 今の仕事の「プレイヤーの所」
    bool chosen = false; // 受け持つ木や掘る物が決まっている
    Cell goal;           // それのマス
    // 受け持つ物を決める間。survey は候補への道のり、refused は行けなかった物。
    bool seeking = false, surveying = false, surveyed = false;
    unsigned seek_wait = 0, refused_count = 0;
    Survey survey;
    Cell refused[8];
    bool asleep = false; // 遠くにいて見えない時の動きのまま。普段の動きに起こしてから使う
    int slot = -1; // 置くと頼んだ枠
};
Unit units[MaxUnits];
Unit *self = nullptr; // 今動かしている住民。下の port が見る
// 外にいる住民の今のマス。毎フレーム 1 回だけ集める。
struct Body { std::uintptr_t object = 0; Cell at; bool standing = false; };
constexpr unsigned MaxBodies = 16;
Body bodies[MaxBodies];
unsigned body_count = 0;
bool wired = false, chop_wired = false, share_wired = false, drop_wired = false, home_wired = false, dig_wired = false, grow_wired = false;
bool keep_chopping = false, drop_on = false;
Target target = Target::Near;
NearFrom near_from = NearFrom::Villager;
unsigned scan_frames = 0;
constexpr unsigned ScanEvery = 30, RestFrames = 600; // 切れる木が無かった住民は、しばらく普段の動きに戻す
struct Rest { std::uint32_t id = 0; unsigned frames = 0; };
Rest rests[MaxUnits];
// 預かった「このマスへ置く」。誰が受け持っているかは、住民の側の仕事を見る。
struct Plan {
    std::int8_t x, y; // 村のマスは 0〜127
    std::uint32_t item;
    std::uint8_t tries = 0, wait = 0;
    bool placed = false; // 置いた。演出が済んでマスに物が入るのを待つ
    Cell cell() const { return {x, y}; }
};
constexpr unsigned MaxPlans = 1024, PlanTries = 4, PlanWait = 60, PlanSettle = 180, PlanAlone = 1800; // PlanAlone: 受け持つ住民がいないまま待つフレーム数
Plan plans[MaxPlans];
std::uint32_t planned_cells[MapCells][MapCells / 32]; // 盤面が毎フレーム引くので、マスごとの印で先に見分ける
unsigned plan_count = 0, plan_alone = 0, scan_plans = 0;
// 何人かに頼んだ仕事の結果は、全員が終わってから 1 つにまとめて知らせる。
struct Tally { unsigned running = 0, good = 0; Event last = Event::None; };
Tally chops, walks, digs;
Note notes[8];
unsigned note_count = 0;
// 返事待ちのまま住民を放した枠。返さないと 4 つの枠が詰まり、プレイヤーのオノも効かなくなる。
struct Left { int slot = -1; bool axe = false; Cell cell; };
Left lefts[4];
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
bool Alive(const Unit &u) { return Listed(u.actor, u.id); }
std::uint32_t &RowOf(std::uintptr_t object) { return At<std::uint32_t>(object + Control, ControlRow); }
bool Ours(const Unit &u) { return RowOf(u.actor) == reinterpret_cast<std::uintptr_t>(&own_row); }
Unit *UnitOf(std::uintptr_t object) {
    for (auto &u : units) if (object && u.actor == object) return &u;
    return nullptr;
}
bool Multiplayer() { return reinterpret_cast<int (*)()>(Net_IsMultiplayer_addr)() != 0; }
// 自分の側が動かしてよい住民か。
bool Owned(std::uintptr_t object) {
    if (!reinterpret_cast<int (*)(std::uintptr_t)>(Authority)(object)) return false;
    if (clock::Offline()) return true;
    const auto shared = At<const std::uintptr_t>(object, Shared);
    return !shared || (memory::Readable(shared, SharedState + 1) && !(At<const std::uint8_t>(shared, SharedState) >> 6));
}
void Post(Event event, unsigned count = 0) {
    if (event == Event::None) return; // 利用者がやめさせた
    for (unsigned i = 0; i < note_count; ++i) if (notes[i].event == event) { notes[i].count += count; return; }
    if (note_count < std::size(notes)) notes[note_count++] = {event, count};
}
void Finish(Tally &tally, unsigned good, Event success, Event failure) {
    if (!tally.running) return;
    tally.good += good;
    if (!good) tally.last = failure;
    if (--tally.running) return;
    if (tally.good) Post(success, tally.good); else Post(tally.last);
    tally = {};
}
void TellHeld(unsigned number, ItemWord item) {
    alignas(4) const struct { std::uint16_t id; std::uint8_t number, unused; } notice{item.id, std::uint8_t(number), 0};
    reinterpret_cast<int (*)(unsigned, const void *)>(SendHeld)(Everyone, &notice);
}
// 相手の側の持ち物も、歩き出すたびに相手の持つ住民のデータの品へ戻る。持ち替えが済んだ後に、そこをオノにしてもらう。
// 先に知らせても、持ち替えの始めにゲームが元の品を知らせるので、上書きされる。
void TellTool(Unit &u) {
    const auto number = At<const std::uint32_t>(u.actor, Number);
    if (!u.held_source || number >= MaxUnits || (u.told != NoNumber && u.told_tool == u.tool)) return;
    if (u.told == NoNumber) u.own_item = At<const ItemWord>(u.held_source, 0);
    u.told = number;
    u.told_tool = u.tool;
    TellHeld(number, {u.tool[0], 0});
}
void TellOwnItem(Unit &u) {
    if (u.told != NoNumber) TellHeld(u.told, u.own_item);
    u.told = NoNumber;
}
// 指す先を戻せば、次の動作の時にゲームが持ち物を元へ戻す。住民がいる時だけ呼ぶ。
void RestoreHeld(Unit &u) {
    if (u.held_source) At<std::uint32_t>(u.actor, HeldSource) = u.held_source;
    u.held_source = 0;
}
void Leave(int slot, bool axe, Cell cell) {
    if (slot < 0) return;
    for (auto &left : lefts) if (left.slot < 0) { left = {slot, axe, cell}; return; }
}
int Poll(int slot) { return reinterpret_cast<int (*)(int)>(AxePoll)(slot); } // 1 = 待ち、2 = 通った、3 = 断られた
void ApplyAxe(Cell cell) { reinterpret_cast<int (*)(int, int, int)>(AxeApply)(0, cell.x, cell.y); }
void SettleLefts() {
    for (auto &left : lefts) if (left.slot >= 0) {
        const int answer = Poll(left.slot);
        if (answer == 1) continue;
        if (answer == 2 && left.axe) ApplyAxe(left.cell);
        left.slot = -1;
    }
}
// 仕事を全部やめ、結果待ちの数を合わせる。
// 水をやる動きの途中でやめる時も、出ている水を止める。住民がいる時だけ呼ぶ。
void StopWater(Unit &u) {
    const auto handle = u.actor + Control + WaterHandle;
    const auto effect = At<const std::uintptr_t>(handle, 0);
    if (effect && At<const std::uint32_t>(handle, 4) == At<const std::uint32_t>(effect, 0x0C)) reinterpret_cast<void (*)(std::uintptr_t)>(StopEffect)(u.actor + Control);
}
void DropWork(Unit &u, Event why) {
    Leave(u.slot, false, {});
    if (u.drop.Pouring() && Alive(u)) StopWater(u);
    if (u.chopping) Finish(chops, u.chop.Count(), Event::Felled, why);
    if (u.walking) Finish(walks, 0, Event::Arrived, why);
    if (u.digging) Finish(digs, u.dig.Get() == Dig::State::Done, Event::Dug, why);
    for (; u.order_count; --u.order_count, u.order_first = (u.order_first + 1) % MaxOrders) {
        const auto work = u.orders[u.order_first].work;
        Finish(work == Work::Walk ? walks : work == Work::Chop ? chops : digs, 0, work == Work::Walk ? Event::Arrived : work == Work::Chop ? Event::Felled : Event::Dug, why);
    }
    u.walk.Cancel(); u.chop.Cancel(); u.dig.Cancel(); u.drop.Cancel();
    u.digging = u.walking = u.chopping = u.keeping = u.dropping = u.throwing = u.planting = u.homing = false;
    u.first = u.count = 0;
    u.slot = -1;
}
void Forget(Unit &u) {
    TellOwnItem(u);
    DropWork(u, Event::Lost);
    u = {};
}
void ClearRoute(std::uintptr_t object) {
    At<std::uint8_t>(object, RouteActive) = 0;
    At<std::uint8_t>(object, Purpose) = PurposeNone;
}
// 住民の更新が来ない時と終了の時。ゲームの関数を呼ばず、普段の表へ直接向け直す。
void Restore(Unit &u) {
    RowOf(u.actor) = u.module + NormalRow + sizeof(Row) * At<const std::uint8_t>(u.actor + Control, ControlKind); // 番号の方は書き換えていない
    ClearRoute(u.actor);
    RestoreHeld(u);
}
void ReleaseUnit(Unit &u, Event why = Event::None) {
    if (!u.actor || u.releasing) return;
    if (Alive(u)) RestoreHeld(u);
    TellOwnItem(u);
    DropWork(u, why);
    u.kept = false;
    u.releasing = true;
    u.release_frames = 0;
}
void ToWorld(Cell cell, float *position) { reinterpret_cast<void (*)(float *, int, int)>(Field_XYToWorld_addr)(position, cell.x, cell.y); }
Cell ToCell(const float *position) {
    Cell cell;
    reinterpret_cast<Field_WorldToCellXZ_t>(Field_WorldToCellXZ_addr)(&cell.x, &cell.y, position);
    return cell;
}
bool OnMap(Cell cell) { return cell.x >= 0 && cell.y >= 0 && cell.x < MapCells && cell.y < MapCells; }
// 普段の歩きと同じ 2 つの条件。後の方は、プレイヤーが立っているマス。
bool Free(Cell cell) {
    return reinterpret_cast<int (*)(int, int)>(CanStand)(cell.x, cell.y) && !reinterpret_cast<int (*)(int, int)>(PlayerOnCell)(cell.x, cell.y);
}
// ほかの預かっている住民が、行き先・切る木・置く先に使っているマス。
bool Claimed(Cell cell) {
    for (const auto &u : units) { // 順番待ちの分は、自分の物も空けておく
        if (!u.actor) continue;
        for (unsigned i = 0; i < u.order_count; ++i)
            if (const auto &order = u.orders[(u.order_first + i) % MaxOrders]; order.chosen && order.to == cell) return true;
        if (&u != self && u.chosen && !u.seeking && u.goal == cell && (u.chop.Busy() || u.dig.Busy())) return true;
    }
    for (const auto &u : units)
        if (u.actor && &u != self &&
            (u.chop.Claims(cell) || u.dig.Claims(cell) || u.drop.Claims(cell) || (u.walk.Busy() && u.walk.Target() == cell))) return true;
    return false;
}
std::uint16_t Angle(const float *from, const float *to) {
    return static_cast<std::uint16_t>(reinterpret_cast<unsigned (*)(const float *, const float *)>(AngleTo)(from, to));
}

// 仕事ごとに持っている歩きのうち、今使っている物。
const Walk &WalkOf(const Unit &u) { return u.chop.Busy() ? u.chop.Walking() : u.dig.Busy() ? u.dig.Walking() : u.drop.Busy() ? u.drop.Walking() : u.walk; }
extern const WalkPort port;
Finder finder; // 道探しは全員で 1 つ
const WalkPort port{
    [] { return At<const std::uint8_t>(self->actor, ActionKind) != 0; },
    [] { reinterpret_cast<int (*)(std::uintptr_t, unsigned)>(StopAction)(self->actor + Action, 0); },
    [] { return At<const std::uint8_t>(self->actor, ActionDone) != 0; },
    [] { At<std::uint8_t>(self->actor, ActionContinue) = 1; },
    [] { return At<const std::uint8_t>(RouteBusy, 0) != 0; },
    [](Cell to) {
        At<std::int8_t>(self->actor, GoalX) = static_cast<std::int8_t>(to.x);
        At<std::int8_t>(self->actor, GoalY) = static_cast<std::int8_t>(to.y);
        const bool made = reinterpret_cast<int (*)(std::uintptr_t)>(self->module + MakeRoute)(self->actor + Control) != 0;
        if (made) At<std::uint8_t>(self->actor, RouteActive) = 1;
        return made;
    },
    [] { return ToCell(&At<const float>(self->actor, ActorPosition)); },
    [](Cell &to) {
        // 近い道（広域の印が 0）は、空の時にゲームの関数が列の手前を読むので、先に確かめる。
        const auto route = self->actor + Route;
        if (!At<const std::uint8_t>(route, RouteWide) && At<const std::uint32_t>(route, RouteFirst) == At<const std::uint32_t>(route, RouteEnd)) return false;
        // 見る方は、長い道の次の区切りの読み込みも兼ねる。0 は「無い」。
        if (!(reinterpret_cast<int (*)(std::uintptr_t)>(self->module + PeekRoute)(self->actor + Route) & 0xFFFF)) return false;
        const auto cell = static_cast<unsigned>(reinterpret_cast<int (*)(std::uintptr_t)>(self->module + TakeRoute)(self->actor + Route));
        to = {int(cell & 0xFF), int(cell >> 8 & 0xFF)};
        return true;
    },
    [](Cell to) {
        float position[3];
        ToWorld(to, position);
        // 最後から 2 つ目はスタックで渡る 0、速さは小数の引数。
        reinterpret_cast<int (*)(std::uintptr_t, unsigned, const float *, const void *, int, float)>(WalkAction)(
            self->actor + Action, 0, position, reinterpret_cast<const void *>(WalkOption), 0, WalkSpeed);
    },
    [](Cell cell) { return OnMap(cell) && reinterpret_cast<int (*)(int, int)>(CanStand)(cell.x, cell.y) != 0; },
    [](Cell cell) {
        if (reinterpret_cast<int (*)(int, int)>(PlayerOnCell)(cell.x, cell.y)) return true; // 体のかかる 4 マス
        for (unsigned i = 0; i < body_count; ++i) {
            const auto &body = bodies[i];
            if (body.object == self->actor) continue;
            const auto *unit = UnitOf(body.object);
            const bool walking = unit && WalkOf(*unit).Heading().x >= 0;
            if (walking && WalkOf(*unit).Heading() == cell) return true;
            // 立っている住民はよける。歩いている住民は、こちらへ向かってくる時だけ。ほかはすぐ空く。
            if (body.at == cell && (walking ? WalkOf(*unit).Heading() == port.here() : body.standing)) return true;
        }
        return false;
    },
    [](Cell cell) {
        for (const auto &u : units) if (u.actor && &u != self && WalkOf(u).Wants(cell)) return true;
        return false;
    },
    [](Cell cell) {
        float position[3];
        ToWorld(cell, position);
        const float *at = &At<const float>(self->actor, ActorPosition);
        return std::hypot(position[0] - at[0], position[2] - at[2]);
    },
    [] { return 15 + 10 * unsigned(self - units); },
    &finder,
};

bool Finished(std::uint8_t kind) { return At<const std::uint8_t>(self->actor, ActionKind) == kind && At<const std::uint8_t>(self->actor, ActionDone); }
// 今のアニメの枠。選び方は、アニメを出す動作の中と同じ（2 番目の枠に体を動かすアニメが無ければ 2 番目）。
struct Anim { int id; std::uintptr_t slot; };
Anim CurrentAnim() {
    const auto model = At<const std::uintptr_t>(self->actor, Model);
    const auto second = At<const std::uint16_t>(model, ModelAnims + 2);
    const bool use_second = second != 0x276 &&
        !(At<const std::uint8_t>(reinterpret_cast<std::uintptr_t (*)(unsigned)>(AnimInfo)(second), 15) & 3);
    return {At<const std::uint16_t>(model, ModelAnims + 2 * use_second), model + ModelSlots + ModelSlotStride * use_second};
}
void Play(int id) {
    reinterpret_cast<int (*)(std::uintptr_t, unsigned, int, int, int, float, float)>(AnimAction)(self->actor + Action, 0, id, 0, 0, 0.0f, AnimBlend);
}
const ItemWord *ItemAt(Cell cell) {
    if (!OnMap(cell)) return nullptr;
    const auto field = static_cast<std::uintptr_t>(reinterpret_cast<Field_GetMapManager_t>(Field_GetMapManager_addr)());
    return field ? reinterpret_cast<const ItemWord *(*)(std::uintptr_t, int, int, int)>(Field_GetItemAtXY_addr)(field, cell.x, cell.y, 0) : nullptr;
}
int Room() { return reinterpret_cast<Room_GetCurrentId_t>(Room_GetCurrentId_addr)(); }
const std::uint8_t *RecordAt(Cell cell) {
    const int index = reinterpret_cast<int (*)(int, int, int)>(FindRecord)(cell.x, cell.y, Room());
    return index < 0 ? nullptr : reinterpret_cast<const std::uint8_t *>(Records + RecordStride * unsigned(index));
}
// 実や品の付いた木か。後ろの引数は、付いていない時の品を受け取る。
bool Bearing(const ItemWord *item, ItemWord &plain) {
    return reinterpret_cast<int (*)(ItemWord *, const ItemWord *)>(ResolveTree)(&plain, item) != 0;
}
bool Choppable(Cell tree) {
    const auto *item = ItemAt(tree);
    if (!item || !reinterpret_cast<int (*)(const ItemWord *)>(AxeCanCut)(item) || Claimed(tree)) return false;
    if (const auto *record = RecordAt(tree); record && (record[RecordFlags] & FlagFelled)) return false; // 倒れている途中。マスはまだ木のまま
    if (!Multiplayer()) return true;
    // 落ちる実や品の置き場所は、プレイヤーのオノでないと相手と揃わない。
    alignas(4) ItemWord plain;
    return share_wired && !Bearing(item, plain);
}
// good に合うマスを、基準（住民かプレイヤー）に近い順に。
Spot PlayerSpot() {
    std::array<float, 3> own;
    if (!player::Position(own)) return {};
    return {true, ToCell(own.data())};
}
// good に合うマスを、here に近い順に。物そのものでなく、となりの立てるマスまでの近さで比べる。
template <class Good> unsigned NearestTo(Cell here, Cell *out, unsigned max, Good good) {
    int ranks[Survey::Max];
    static_assert(Survey::Max >= Places::Max && Survey::Max >= MaxUnits);
    unsigned count = 0;
    for (int dy = -ChopRange; dy <= ChopRange; ++dy) for (int dx = -ChopRange; dx <= ChopRange; ++dx) {
        const Cell cell{here.x + dx, here.y + dy};
        if (!good(cell)) continue;
        const int rank = Nearness(cell, here, port.open);
        if (count == max && rank >= ranks[count - 1]) continue;
        unsigned at = count < max ? count++ : count - 1;
        for (; at && ranks[at - 1] > rank; --at) { out[at] = out[at - 1]; ranks[at] = ranks[at - 1]; }
        out[at] = cell;
        ranks[at] = rank;
    }
    return count;
}
template <class Good> unsigned Nearest(Cell *out, unsigned max, Good good) {
    Cell here = port.here();
    if (near_from == NearFrom::Player)
        if (const Spot spot = self->spot.known ? self->spot : PlayerSpot(); spot.known) here = spot.at;
    return NearestTo(here, out, max, good);
}
// ---- 受け持つ物を、手の空いた住民みんなの合計で決める ----
void Seek(Unit &u) { u.seeking = true; u.surveying = u.surveyed = u.chosen = false; u.seek_wait = 0; }
bool Refused(const Unit &u, Cell cell) {
    for (unsigned i = 0; i < u.refused_count; ++i) if (u.refused[i] == cell) return true;
    return false;
}
// まだ受け持ちの決まっていない住民か。やめて片付けている間は入れない。
bool Seeking(const Unit &u, bool chop) {
    if (!u.actor || u.releasing || !u.seeking) return false;
    return chop ? u.chop.Busy() && u.chop.Get() <= Chop::State::Choose : u.dig.Busy() && u.dig.Get() <= Dig::State::Choose;
}
bool Diggable(Cell cell);
bool StandFor(Cell stand, Cell cell);
// 道のりは 1 人ずつ、持ち替えの間に調べておく。道探しを使えるのは 1 度に 1 人。
void StepSurvey() {
    for (auto &u : units) {
        const bool chop = u.chop.Busy();
        if (!Seeking(u, chop) || u.surveyed) continue;
        self = &u;
        const Cell here = port.here();
        if (!u.surveying) {
            u.surveying = true;
            const auto good = [&](Cell cell) { return !Refused(u, cell) && (chop ? Choppable(cell) : Diggable(cell)); };
            u.survey.count = Nearest(u.survey.cells, Survey::Max, good);
            u.survey.Begin(here);
        }
        u.surveyed = u.survey.Step(finder, here, port.open, StandFor);
        self = nullptr;
        return;
    }
}
constexpr unsigned SeekTogether = 120; // ほかの人の道のりが調べ終わるのを待つフレーム数
Match<MaxUnits, MaxUnits * Survey::Max> match;
Cell pool[MaxUnits * Survey::Max];
long long costs[MaxUnits][MaxUnits * Survey::Max];
bool solved = false; // 計算は 1 フレームに 1 人分だけ
// 今決めるのは自分の分だけ。残りの人は、自分の番に同じ計算をする。決まった組を除いても、残りの一番良い組み合わせは変わらない。
Next NextTarget(Cell &out, bool chop) {
    auto &me = *self;
    if (!me.seeking) { me.refused_count = 0; Seek(me); }
    if (!me.surveyed) return Next::Waiting;
    const Unit *members[MaxUnits];
    unsigned count = 0, pooled = 0, mine = 0;
    ++me.seek_wait;
    if (solved) return Next::Waiting;
    for (const auto &u : units) {
        if (!Seeking(u, chop)) continue;
        if (!u.surveyed) { if (me.seek_wait < SeekTogether) return Next::Waiting; continue; }
        if (&u == &me) mine = count;
        members[count++] = &u;
        for (unsigned i = 0; i < u.survey.count; ++i) {
            const Cell cell = u.survey.cells[i];
            if (std::find(pool, pool + pooled, cell) == pool + pooled && (chop ? Choppable(cell) : Diggable(cell))) pool[pooled++] = cell;
        }
    }
    // 基準がプレイヤーなら、プレイヤーに近い物から片付ける事が先。同じ物を分け合う時に、道のりの合計で比べる。
    for (unsigned row = 0; row < count; ++row) {
        const auto &u = *members[row];
        const bool by_player = near_from == NearFrom::Player && u.spot.known;
        for (unsigned column = 0; column < pooled; ++column) {
            const int path = u.survey.To(pool[column]);
            costs[row][column] = path < 0 || Refused(u, pool[column]) ? match.Never
                : path + (by_player ? static_cast<long long>(Nearness(pool[column], u.spot.at, port.open)) << 16 : 0);
        }
    }
    int result[MaxUnits];
    match.Solve(count, pooled, [](unsigned row, unsigned column) { return costs[row][column]; }, result);
    solved = true;
    if (result[mine] < 0) { me.seeking = false; return Next::None; }
    out = me.goal = pool[result[mine]];
    me.chosen = true;
    me.seeking = false;
    return Next::Found;
}
void GiveUp(Cell cell) {
    auto &u = *self;
    if (u.refused_count == std::size(u.refused)) { u.survey.count = 0; u.seeking = u.surveyed = true; return; } // もう無い事にする
    u.refused[u.refused_count++] = cell;
    Seek(u);
}
unsigned NearTrees(Cell *out, unsigned max) { return Nearest(out, max, Choppable); }
void HitSound() { reinterpret_cast<void (*)(std::uintptr_t, std::uint32_t)>(PlaySound)(self->actor + Voice, AxeHitSound); }
// マスの記録に空きがあるか。無い時に頼むと、ゲームの関数は表の外へ書く。
bool RecordLeft() {
    for (unsigned i = 0; i < RecordCount; ++i) if (!At<const std::uint8_t>(Records + RecordStride * i, RecordState)) return true;
    return false;
}
// 今この場所にいないプレイヤーの番号。4 人そろっていれば -1。
int AbsentPlayer() {
    for (int i = 3; i >= 0; --i) if (!reinterpret_cast<std::uintptr_t (*)(int, int)>(ActingPlayer)(i, 1)) return i;
    return -1;
}
// 「前の品を消して、後の品を置く」を相手へ知らせる。置く知らせだけだと、前の品の絵が残る。
// 置いた人がその場にいない知らせを受けると、ゲームは演出も音も無しで、品だけをマスに入れる。いる人の番号だと「その場で大きくなって出る」。
void TellReplaced(ItemWord before, ItemWord after, unsigned player, std::uint8_t room, Cell cell) {
    const auto send = reinterpret_cast<int (*)(int, unsigned, const void *, unsigned)>(SendPacket);
    alignas(4) const EraseNotice erase = MakeErase(before, room, cell);
    const int absent = AbsentPlayer();
    alignas(4) const PlaceNotice place = MakePlace(after, absent < 0 ? player : unsigned(absent), room, cell);
    send(PacketErase, Everyone, &erase, sizeof(erase));
    send(PacketPlace, Everyone, &place, sizeof(place));
}
// 多人数の時の 1 打。プレイヤーの頼み方だと、相手の側に「プレイヤーが当てるのを待つ記録」が残り、その木を誰も切れなくなる。
// 揺れと倒れる動きは自分の側だけで行い、倒れる 1 打の時だけ、木を消して切り株を置くと知らせる。
Strike StrikeShared(Cell tree) {
    const auto *item = ItemAt(tree);
    HitCell at;
    if (!item || !FindHits(tree, at) || reinterpret_cast<int (*)(int, int, int)>(FindActive)(tree.x, tree.y, RoomHere) != -1) return Strike::Missed;
    if (const auto *record = RecordAt(tree)) { // 前の 1 打の揺れがまだ続いている。打数を確定させる
        if (record[RecordKind] != KindAxe || (record[RecordFlags] & FlagFelled)) return Strike::Missed;
        reinterpret_cast<int (*)(int, int, int)>(CancelRecord)(tree.x, tree.y, Room());
        reinterpret_cast<void (*)(int, int, int, int)>(Field_MarkDirty_addr)(tree.x, tree.y, 1, 0);
    }
    const auto definition = static_cast<std::uintptr_t>(reinterpret_cast<int (*)(const ItemWord *)>(Item_GetFieldObjDef_addr)(item));
    alignas(4) const ItemWord before = *item;
    alignas(4) ItemWord after = before;
    if (!RecordLeft() || !definition || Bearing(item, after)) return Strike::Missed;
    const unsigned hits = At<const std::uint32_t>(g_TreeHitCounts_addr, at.word * 4) >> at.shift & 3;
    const bool felled = FellsNext(At<const std::int8_t>(definition, 13), hits);
    if (felled) reinterpret_cast<int (*)(ItemWord *)>(ToStump)(&after);
    const int player = reinterpret_cast<vc_A_GETONLINEPLAYERINDEX_t>(vc_A_GETONLINEPLAYERINDEX_addr)();
    const auto room = std::uint8_t(Room());
    const bool side = At<const std::int16_t>(self->actor, 0x2E) > 0; // 倒れる向き
    const int flags = int(hits << 6) | (felled ? FlagFelled : 0) | (side ? 2 : 0);
    alignas(4) const ItemWord empty;
    reinterpret_cast<int (*)(int, int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, const void *)>(ApplyRecord)(
        KindAxe, player, &before, &after, &empty, tree.x, tree.y, room, flags, nullptr);
    if (!reinterpret_cast<int (*)(int, int, int)>(AxeApply)(0, tree.x, tree.y)) return Strike::Missed;
    HitSound();
    if (!felled) return Strike::Hit;
    TellReplaced(before, after, unsigned(player), room, tree);
    return Strike::Felled;
}
Strike StrikeTree(Cell tree) {
    if (Multiplayer()) return StrikeShared(tree);
    const int slot = reinterpret_cast<int (*)(int, int, int)>(Player_BeginFieldObjAction_addr)(tree.x, tree.y, 1);
    if (slot < 0) return Strike::Missed;
    const bool felled = reinterpret_cast<const DropData *>(g_DropDataTable_addr)[slot].Flags & FlagFelled; // 枠が空く前に読む
    const int answer = Poll(slot); // 1 人の時は、すぐ返事が来る
    if (answer == 1) Leave(slot, true, tree);
    if (answer != 2) return Strike::Missed;
    ApplyAxe(tree);
    HitSound();
    return felled ? Strike::Felled : Strike::Hit;
}
void FaceCell(Cell cell) {
    float position[3];
    ToWorld(cell, position);
    const std::uint16_t angle = Angle(&At<const float>(self->actor, ActorPosition), position);
    reinterpret_cast<int (*)(std::uintptr_t, unsigned, const std::uint16_t *, const void *, int, float)>(TurnAction)(
        self->actor + Action, 0, &angle, reinterpret_cast<const void *>(TurnOption), 0, AnimBlend);
}
bool StandFor(Cell stand, Cell cell) {
    if (!OnMap(stand) || !Free(stand) || Claimed(stand)) return false;
    float position[3];
    ToWorld(stand, position);
    return reinterpret_cast<int (*)(int, int, const float *)>(AxeReaches)(cell.x, cell.y, position) != 0;
}
bool AnimAt(int id, float frame) {
    const auto anim = CurrentAnim();
    return anim.id == id && reinterpret_cast<int (*)(std::uintptr_t, float)>(AnimCrossed)(anim.slot, frame);
}
// 道具へ持ち替える。0 なら元の物へ戻す。
void Hold(const std::uint16_t *tool) {
    auto &source = At<std::uint32_t>(self->actor, HeldSource);
    if (tool) { // 道具から道具へも持ち替えられる。戻す先は、始めに持っていた物のまま
        if (!self->held_source) self->held_source = source;
        self->tool = tool;
        source = reinterpret_cast<std::uintptr_t>(tool);
    } else {
        RestoreHeld(*self);
        TellOwnItem(*self);
    }
    reinterpret_cast<int (*)(std::uintptr_t, unsigned, std::uintptr_t)>(HoldAction)(self->actor + Action, 0, source);
}
bool Held() {
    if (!Finished(KindHold)) return false;
    TellTool(*self);
    return true;
}
void Sound(std::uint32_t id) { reinterpret_cast<void (*)(std::uintptr_t, std::uint32_t)>(PlaySound)(self->actor + Voice, id); }
// 当たった所から散る木くず。竹だけ別の粒。
void Chips(Cell cell, bool bamboo) {
    alignas(4) float at[3];
    ToWorld(cell, at);
    at[1] = At<const float>(self->actor, ActorPosition + 4) + HandHeight;
    alignas(4) const std::int16_t angle[4] = {0, std::int16_t(At<const std::int16_t>(self->actor, Rotation) - 30208), 0, 0};
    reinterpret_cast<int (*)(int, const float *, const void *, const void *, int, int)>(Particle)(bamboo ? 515 : 541, at, angle, reinterpret_cast<const void *>(ParticleScale), 1, 0);
}
const ChopPort chop_port{
    port, NearTrees, Choppable, StandFor,
    [](bool axe) { Hold(axe ? Axe : nullptr); },
    Held,
    FaceCell,
    [] { return Finished(KindTurn); },
    [] { Play(AxeSwing); },
    [] { Play(AxeHit); },
    [] { return Finished(KindAnim); },
    [] { return AnimAt(AxeHit, AxeHitFrame); },
    [](Cell cell) {
        const auto *item = ItemAt(cell);
        const bool bamboo = dig_wired && item && reinterpret_cast<unsigned (*)(const ItemWord *)>(ItemKind)(item) == 25;
        const auto result = StrikeTree(cell);
        if (dig_wired && result != Strike::Missed) Chips(cell, bamboo); // 粒の関数は、掘る方の照合で確かめている
        return result;
    },
    [](Cell &target) { return NextTarget(target, true); }, GiveUp,
    [] { return near_from == NearFrom::Player; },
};
bool IsBuried(const ItemWord &item) { return (item.flags & BuriedFlag) != 0; }
bool Buried(Cell cell) { const auto *item = ItemAt(cell); return item && IsBuried(*item); }
// 掘り起こせる物: 埋まっている品と、枯れ木 1・切り株 2・苗 3 5 7 22 26・低木 23。岩は掘れず、花と雑草は掘ると消えるだけなので入れない。
bool Diggable(Cell cell) {
    const auto *item = ItemAt(cell);
    if (!item || (item->id & 0x7FFF) == ItemWord{}.id || Claimed(cell) || RecordAt(cell)) return false;
    if (IsBuried(*item)) return true;
    const unsigned kind = reinterpret_cast<unsigned (*)(const ItemWord *)>(ItemKind)(item);
    constexpr std::uint32_t kinds = 1u << 1 | 1u << 2 | 1u << 3 | 1u << 5 | 1u << 7 | 1u << 22 | 1u << 23 | 1u << 26;
    return kind < 32 && (kinds >> kind & 1u);
}
// 土の粒。砂の上では砂の粒。
void Dirt(Cell cell, int soil, int sand) {
    alignas(4) float at[3];
    reinterpret_cast<void (*)(float *, int, int)>(Field_TileToWorld_addr)(at, cell.x, cell.y);
    const bool on_sand = reinterpret_cast<int (*)(const float *, int)>(GroundKind)(at, 0) == Sand;
    alignas(4) const std::int16_t angle[4] = {0, At<const std::int16_t>(self->actor, Rotation), 0, 0};
    reinterpret_cast<int (*)(int, const float *, const void *, const void *, int, int)>(Particle)(on_sand ? sand : soil, at, angle, reinterpret_cast<const void *>(ParticleScale), 1, 0);
}
void DigEffects(Cell cell, bool buried) {
    if (AnimAt(buried ? ScoopLift : ScoopUproot, DigInFrame)) Sound(DigInSound);
    if (buried) {
        if (AnimAt(ScoopLift, UnburyDirtFrame)) Dirt(cell, 354, 353);
        return;
    }
    if (AnimAt(ScoopUproot, RootFrame)) Dirt(cell, 409, 408);
    if (AnimAt(ScoopUproot, UprootDirtFrame)) Dirt(cell, 351, 352);
    if (AnimAt(ScoopUproot, UprootFrame)) Sound(DigOutSound); // 物が抜ける時
}
// 引き抜かれた物は、掘ったプレイヤーから見て奥へ飛ぶ。掘った住民から見て奥へ、向きを直す。
void AimUprooted(Cell cell) {
    const auto scene = At<const std::uintptr_t>(g_FgobjProc_addr, 0);
    if (!scene) return;
    float to[3];
    ToWorld(cell, to);
    const float angle = float(Angle(&At<const float>(self->actor, ActorPosition), to)) * (3.14159265f / 32768.0f);
    for (auto object = At<const std::uintptr_t>(scene, SceneObjects); object; object = At<const std::uintptr_t>(object, 0x08)) {
        const auto kind = At<const std::uint32_t>(object, 0);
        if ((kind != UprootedObject && kind != UprootedAnimated) || At<const int>(object, 0x28) != cell.x || At<const int>(object, 0x2C) != cell.y) continue;
        At<float>(object, 0x130) = std::sin(angle);
        At<float>(object, 0x138) = std::cos(angle);
    }
}
// 1 人の時も多人数の時も、マスの記録を自分の側で作って確定させる。プレイヤーの頼み方だと、持ち物の空きを見る種別に分かれ、相手の側には記録が残る。
Dug DigUp(Cell cell) {
    const auto *item = ItemAt(cell);
    if (!item || !Diggable(cell) || reinterpret_cast<int (*)(int, int, int)>(FindActive)(cell.x, cell.y, RoomHere) != -1 || !RecordLeft()) return Dug::Missed;
    alignas(4) const ItemWord before = *item, empty, hole{HoleItem, 0};
    const bool buried = IsBuried(before);
    const int player = reinterpret_cast<vc_A_GETONLINEPLAYERINDEX_t>(vc_A_GETONLINEPLAYERINDEX_addr)();
    const auto room = std::uint8_t(Room());
    reinterpret_cast<int (*)(int, int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, const void *)>(ApplyRecord)(
        buried ? KindUnbury : KindUproot, player, &before, &hole, &empty, cell.x, cell.y, room, 0, nullptr);
    ApplyAxe(cell);
    if (item = ItemAt(cell); !item || (item->id == before.id && item->flags == before.flags)) return Dug::Missed; // 演出の枠が無かった
    if (Multiplayer()) TellReplaced(before, hole, unsigned(player), room, cell);
    if (!buried) { AimUprooted(cell); return Dug::Gone; }
    Sound(DigItemSound);
    alignas(4) ItemWord found = before;
    reinterpret_cast<void (*)(ItemWord *)>(Unbury)(&found);
    self->found = found;
    return Dug::Found;
}
// カメラの方へ少しずつ向く。
void FaceCamera() {
    auto &angle = At<std::int16_t>(self->actor, Rotation);
    angle = std::int16_t(angle > 2048 ? angle - 2048 : angle < -2048 ? angle + 2048 : 0);
    At<std::int16_t>(self->actor, RotationTarget) = angle;
}
// 掘り出した品を描く。1 フレーム分なので、毎フレーム呼ぶ。同じ持ち主と品で続けて呼ぶ間は、同じ絵を動かす。
void DrawFound(const float *at, float size) {
    alignas(4) const ItemWord item = self->found;
    const float scale[3] = {size, size, size};
    reinterpret_cast<int (*)(const ItemWord *, const float *, const float *, std::uintptr_t, int, int, int, int, float)>(ShowItem)(&item, at, scale, self->actor, 1, 0, 0, 0, 8.0f);
}
bool HandPoint(float *at) {
    const auto model = At<const std::uintptr_t>(self->actor, Model);
    return reinterpret_cast<int (*)(std::uintptr_t, float *, int, int)>(HandPosition)(model, at, At<const int>(model, HandBone), 1) != 0;
}
// スコップの先。
void CarryFound() {
    FaceCamera();
    const auto model = reinterpret_cast<std::uintptr_t (*)(std::uintptr_t)>(At<const std::uint32_t>(At<const std::uint32_t>(self->actor, 0), ToolModelSlot))(self->actor);
    const auto tool = model ? reinterpret_cast<std::uintptr_t (*)(std::uintptr_t)>(ToolOf)(model) : 0;
    alignas(4) float at[3];
    alignas(4) const float tip[3] = {0, 0, 16};
    if (tool && reinterpret_cast<int (*)(std::uintptr_t, float *, const float *, int)>(ToolPoint)(tool, at, tip, 1)) DrawFound(at, 1.0f);
}
void ShowFound() {
    FaceCamera();
    alignas(4) float at[3];
    if (!HandPoint(at)) return;
    at[1] -= 2.0f; at[2] += 6.0f; // 手のひらの分。プレイヤーが見せる時と同じ
    DrawFound(at, 1.0f);
}
// しまう: 9 コマ目に音が鳴り、それまでに縮みながら消える。
void StowFound(unsigned frame) {
    if (AnimAt(ScoopStow, StowFrame)) Sound(StowSound);
    alignas(4) float at[3];
    if (float(frame) >= StowFrame || !HandPoint(at)) return;
    DrawFound(at, 1.0f - float(frame) / StowFrame);
}
const DigPort dig_port{
    port,
    [](Cell *out, unsigned max) { return Nearest(out, max, Diggable); },
    Diggable, Buried, StandFor,
    [](bool scoop) { Hold(scoop ? Scoop : nullptr); },
    Held, FaceCell,
    [] { return Finished(KindTurn); },
    [] { Play(ScoopSwing); }, // 音が鳴るのは空振りの時だけ
    [](bool buried) { Play(buried ? ScoopLift : ScoopUproot); },
    DigEffects,
    [] { return Finished(KindAnim); },
    // 根ごと掘る物は、突き刺すのと同時に動き始める。揺れてから抜けるまでの間は、物の側が持っている。
    [](bool buried) { return !buried || AnimAt(ScoopLift, UnburyFrame); },
    [] { return AnimAt(ScoopLift, LiftFrame); },
    DigUp, CarryFound, ShowFound,
    [] { Play(ScoopStow); },
    StowFound,
    [](Cell &target) { return NextTarget(target, false); }, GiveUp,
    [] { return near_from == NearFrom::Player; },
};
const Job &CurrentJob() { return self->jobs[self->first]; }
int PlaceMode(const Job &job) { return job.kind == PlacePlant || job.growth.known; } // 0 = 置ける地面か、1 = 植えられる地面か
int &WaitOf(const Unit &u) { return At<int>(u.actor + Control, ControlWait); }
// 穴を掘れる地面か。0 = 土、1 = 砂。
bool CanDig(Cell cell) { return unsigned(reinterpret_cast<int (*)(int, int, int)>(GroundClass)(cell.x, cell.y, 0)) <= 1; }
void SetCell(Cell cell, ItemWord item) {
    alignas(4) const ItemWord word = item;
    reinterpret_cast<void *(*)(int, int, int, int, const ItemWord *)>(Field_SetItemAt_addr)(cell.x, cell.y, 0, Room(), &word);
    reinterpret_cast<void (*)(int, int, int, int)>(Field_MarkDirty_addr)(cell.x, cell.y, 0, 0);
}
void TellErased(ItemWord item, Cell cell) {
    if (!Multiplayer()) return;
    alignas(4) const EraseNotice erase = MakeErase(item, std::uint8_t(Room()), cell);
    reinterpret_cast<int (*)(int, unsigned, const void *, unsigned)>(SendPacket)(PacketErase, Everyone, &erase, sizeof(erase));
}
// 置く頼みの枠の返事。
Answer SlotAnswer() {
    if (self->slot < 0) return Answer::Accepted; // 頼まずに自分で置いた
    const int answer = Poll(self->slot);
    if (answer == 1) return Answer::Waiting;
    self->slot = -1;
    return answer == 2 ? Answer::Accepted : Answer::Refused;
}
const NurturePort nurture_port{
    [](NurturePort::Tool tool) { Hold(tool == NurturePort::Tool::Scoop ? Scoop : tool == NurturePort::Tool::Can ? Can : nullptr); },
    Held, FaceCell,
    [] { return Finished(KindTurn); },
    [] { Play(ScoopSwing); },
    [] { Play(ScoopDig); },
    [](Cell cell) {
        if (AnimAt(ScoopDig, DigDirtFrame)) Dirt(cell, 351, 352);
        if (AnimAt(ScoopDig, DigInFrame)) Sound(DigInSound);
    },
    [] { return AnimAt(ScoopDig, DigFrame); },
    // プレイヤーの頼み方を使わない理由は、掘り起こす時（DigUp）と同じ。
    [](Cell cell) {
        const auto *item = ItemAt(cell);
        if (!item || (item->id & 0x7FFF) != ItemWord{}.id || RecordAt(cell) || !CanDig(cell) || !RecordLeft() ||
            reinterpret_cast<int (*)(int, int, int)>(FindActive)(cell.x, cell.y, RoomHere) != -1) return false;
        alignas(4) const ItemWord empty, hole{HoleItem, 0};
        const int player = reinterpret_cast<vc_A_GETONLINEPLAYERINDEX_t>(vc_A_GETONLINEPLAYERINDEX_addr)();
        reinterpret_cast<int (*)(int, int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, const void *)>(ApplyRecord)(
            KindDig, player, &empty, &hole, &empty, cell.x, cell.y, Room(), 0, nullptr);
        ApplyAxe(cell);
        if (!RecordAt(cell)) return false; // 演出の枠が無かった
        if (Multiplayer()) TellReplaced({}, hole, unsigned(player), std::uint8_t(Room()), cell);
        return true;
    },
    [](Cell cell) { const auto *item = ItemAt(cell); return item && (item->id & 0x7FFF) == HoleItem && !RecordAt(cell); },
    [] { Play(Think); },
    [](Cell cell) {
        alignas(4) const ItemWord show = CurrentJob().growth.show;
        const float *at = &At<const float>(self->actor, ActorPosition);
        alignas(4) const float from[3] = {at[0], at[1] + HandHeight, at[2]};
        reinterpret_cast<int (*)(const ItemWord *, int, int, const float *)>(TossHole)(&show, cell.x, cell.y, from);
        Sound(DropSound);
    },
    [] { Play(ScoopBury); },
    [](Cell cell) {
        if (AnimAt(ScoopBury, BuryDirtFrame)) Dirt(cell, 349, 350);
        if (AnimAt(ScoopBury, BurySoundFrame)) Sound(BurySound);
        if (AnimAt(ScoopBury, BuryEndFrame)) Sound(BuryEndSound);
    },
    [] { return AnimAt(ScoopBury, CloseFrame); },
    // 穴の絵を、縮みながら消える物に替える。プレイヤーが埋める時はこの後を記録が引き継ぐが、ここでは続けて置くので、消えるだけの形（1）で頼む。
    [](Cell cell) {
        alignas(4) const ItemWord hole{HoleItem, 0};
        reinterpret_cast<int (*)(const ItemWord *, int, int, int, int)>(CloseHole)(&hole, cell.x, cell.y, 1, 1);
        SetCell(cell, {});
        TellErased(hole, cell);
    },
    [](Cell cell) {
        const auto control = self->actor + Control;
        ToWorld(cell, &At<float>(control, ControlGoal));
        WaitOf(*self) = 0;
        reinterpret_cast<int (*)(std::uintptr_t)>(self->module + WaterBegin)(control);
    },
    // 動きが済んだ後に呼ぶと、ゲームは次の花を探しに行く。済む前だけ呼ぶ。
    [] { reinterpret_cast<int (*)(std::uintptr_t)>(self->module + WaterStep)(self->actor + Control); },
    [] { StopWater(*self); },
    [] { return Finished(KindAnim); },
    [](Cell cell) {
        const auto *item = ItemAt(cell);
        if (!item || (item->id & 0x7FFF) != CurrentJob().growth.first.id || RecordAt(cell) ||
            reinterpret_cast<int (*)(int, int, int)>(FindActive)(cell.x, cell.y, RoomHere) != -1) return false;
        const ItemWord before = *item; // 水をやった印が付いている
        SetCell(cell, {});
        TellErased(before, cell);
        return true;
    },
    [](Cell cell, bool goal) {
        const Job &job = CurrentJob();
        alignas(4) const ItemWord empty, item = goal ? job.item : job.growth.first;
        self->planting = true; // 1 人の時は、頼んだ中で演出まで進む
        self->slot = reinterpret_cast<int (*)(int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, int, int, int)>(PlaceItem)(
            PlacePlant, &empty, &item, &empty, cell.x, cell.y, 0, 0, 0, 0, 0);
        if (self->slot < 0) { self->planting = false; return Answer::Waiting; }
        return Answer::Accepted;
    },
    [] {
        const auto answer = SlotAnswer();
        if (answer != Answer::Waiting) self->planting = false;
        if (answer == Answer::Accepted) Sound(GrowSound);
        return answer;
    },
};
// 向く・考える・置く・待つ、の流れは、ゲームの住民が花を植える時と同じ。始めの 2 つはゲームの関数に任せ、植える所だけを頼まれた品と種別に替える。
// 誰かが立っているか、ほかの住民が使う所か。
bool Occupied(Cell cell) {
    if (Claimed(cell) || reinterpret_cast<int (*)(int, int)>(PlayerOnCell)(cell.x, cell.y)) return true;
    for (unsigned i = 0; i < body_count; ++i) if ((!self || bodies[i].object != self->actor) && bodies[i].at == cell) return true;
    return false;
}
// エディターで決めたマスへ投げ入れられるか。エディターと同じで、地形は問わない。誰かが立っている間は待つ。
bool CanThrowTo(Cell cell) {
    if (!OnMap(cell) || Occupied(cell) || RecordAt(cell)) return false;
    const auto *item = ItemAt(cell);
    return item && (item->id & 0x7FFF) == ItemWord{}.id;
}
const DropPort drop_port{
    port,
    [](Cell cell) {
        if (CurrentJob().planned && !CurrentJob().growth.known) return CanThrowTo(cell);
        return OnMap(cell) && !Claimed(cell) && (!CurrentJob().growth.known || CanDig(cell)) &&
               reinterpret_cast<int (*)(int, int, int, int, int)>(CanPlace)(cell.x, cell.y, RoomHere, PlaceMode(CurrentJob()), 1) != 0;
    },
    StandFor,
    [](Cell cell) {
        self->settled = false;
        ToWorld(cell, &At<float>(self->actor + Control, ControlGoal));
        reinterpret_cast<void (*)(std::uintptr_t)>(self->module + PlantBegin)(self->actor + Control);
    },
    [] {
        const auto control = self->actor + Control;
        if (At<const std::uint8_t>(control, ControlStage) == 0) reinterpret_cast<int (*)(std::uintptr_t)>(self->module + PlantThink)(control);
        return At<const std::uint8_t>(control, ControlStage) != 0;
    },
    [] {}, // 考える動作は、上の段が始めている
    [] { return self->settled && WaitOf(*self) == 0; },
    [] { return WaitOf(*self) == 0; },
    [](Cell cell) {
        const Job &job = CurrentJob();
        alignas(4) const ItemWord empty;
        self->throwing = job.kind == PlaceGrow; // 1 人の時は、頼んだ中で演出まで進む
        if (self->throwing && (job.planned || (Multiplayer() && AbsentPlayer() >= 0))) {
            // 普通に頼むと、置ける地形かを見て断られる。通信中は、相手の画面では「その場で大きくなって出る」演出と、模様を貼る音になる。自分の側だけ投げて、相手には品だけを伝える。
            const auto *item = ItemAt(cell);
            if (!item || (item->id & 0x7FFF) != ItemWord{}.id || RecordAt(cell) || !RecordLeft() ||
                reinterpret_cast<int (*)(int, int, int)>(FindActive)(cell.x, cell.y, RoomHere) != -1) {
                self->throwing = false;
                return Answer::Refused;
            }
            const int player = reinterpret_cast<vc_A_GETONLINEPLAYERINDEX_t>(vc_A_GETONLINEPLAYERINDEX_addr)();
            const auto room = std::uint8_t(Room());
            reinterpret_cast<int (*)(int, int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, const void *)>(ApplyRecord)(
                PlaceGrow, player, &empty, &job.item, &job.show, cell.x, cell.y, room, 0, nullptr);
            if (Multiplayer()) TellReplaced({}, job.item, unsigned(player), room, cell);
            self->settled = true;
            WaitOf(*self) = PlantAfter;
            return Answer::Accepted;
        }
        self->slot = reinterpret_cast<int (*)(int, const ItemWord *, const ItemWord *, const ItemWord *, int, int, int, int, int, int, int)>(PlaceItem)(
            job.kind, &empty, &job.item, &job.show, cell.x, cell.y, 0, 0, 0, 0, 0);
        if (self->slot < 0) return Answer::Waiting;
        self->settled = true;
        WaitOf(*self) = PlantAfter;
        return Answer::Accepted;
    },
    SlotAnswer,
    nurture_port,
    [] { return CurrentJob().growth.known; },
    [] { return CurrentJob().growth.later; },
    [](Cell stand) { return OnMap(stand) && Free(stand) && !Claimed(stand); },
};

// 家の前まで歩き、扉から入れる。遠くにいる時・道が無い時・通信中は、ゲームと同じく扉の動きなしで家の中にする。
void StepHome(Unit &u) {
    if (!u.away && u.walk.Busy()) { u.walk.Step(port); return; }
    const auto control = u.actor + Control;
    const auto data = At<const std::uintptr_t>(u.actor, SaveData);
    if (!data || !memory::Readable(data + Place, 1)) { u.homing = false; return; }
    const auto change = reinterpret_cast<void (*)(std::uintptr_t, unsigned)>(u.module + ChangeKind);
    const auto stay = [&] {
        alignas(8) GohanNativeDate until = *reinterpret_cast<Date_GetRaw_t>(Date_GetRaw_addr)();
        alignas(8) std::uint32_t stamp[2]; // 欄は 4 の倍数の番地に無い
        reinterpret_cast<int (*)(void *, int, int, int, int)>(AddTime)(&until, 0, 0, StayMinutes, 0); // 日・時・分・秒
        reinterpret_cast<void *(*)(void *, const void *)>(ToStamp)(stamp, &until);
        std::memcpy(reinterpret_cast<void *>(data + HomeUntil), stamp, sizeof(stamp));
    };
    if (!u.away && u.walk.Get() == Walk::State::Arrived && clock::Offline() && ++u.door_wait < DoorWaitLimit) {
        if (port.moving()) { port.stop(); return; }
        if (!port.step_done()) return;
        const auto houses = At<const std::uintptr_t>(Houses, 0);
        if (At<const std::uint8_t>(HousesStep, 0) != HousesReady || !houses) return;
        const auto house = reinterpret_cast<std::uintptr_t (*)(std::uintptr_t, const float *)>(NearHouse)(houses, &At<const float>(u.actor, ActorPosition));
        if (!house || !reinterpret_cast<int (*)(std::uintptr_t, std::uintptr_t)>(AskDoor)(u.actor, house)) return;
        stay();
        Forget(u); // この後はゲームが動かす
        change(control, KindEnter);
        return;
    }
    const auto number = At<const std::uint32_t>(u.actor, Number);
    stay();
    reinterpret_cast<int (*)(std::uintptr_t, int)>(SetPlace + Thumb)(data, PlaceHome);
    reinterpret_cast<int (*)(int, int, int)>(HouseLight)(int(number), 0, 0);
    alignas(4) const std::uint8_t notice[4] = {std::uint8_t(number), NoticeHome};
    reinterpret_cast<int (*)(unsigned, const void *)>(TellPlace)(Everyone, notice);
    Forget(u);
    change(control, KindHome);
}
// ゲームの住民の更新の中で、預かっている間だけ毎フレーム呼ばれる。
void Drive(std::uintptr_t control) {
    const auto object = At<const std::uintptr_t>(control, ControlActor);
    auto *unit = UnitOf(object);
    if (!unit || unit->releasing) {
        const auto base = unit ? unit->module : ModuleOf(object);
        if (!base) return;
        At<std::uint8_t>(object, RouteActive) = 0;
        reinterpret_cast<void (*)(std::uintptr_t, unsigned)>(base + ChangeKind)(control, 0);
        At<std::uint8_t>(object, Purpose) = PurposeNone;
        if (unit) Forget(*unit);
        return;
    }
    if (!Owned(object)) return; // 次の Step で放す
    if (unit->asleep && !unit->homing) { // 近くへ来た時にゲームが行う切り替えと同じ。終わりに表が書き直されるので、もう一度向ける
        unit->asleep = false;
        reinterpret_cast<void (*)(std::uintptr_t, unsigned)>(unit->module + ChangeKind)(control, 0);
        ClearRoute(object);
        RowOf(object) = reinterpret_cast<std::uintptr_t>(&own_row);
        return;
    }
    self = unit;
    if (unit->chop.Busy()) unit->chop.Step(chop_port);
    else if (unit->dig.Busy()) unit->dig.Step(dig_port);
    else if (unit->drop.Busy()) unit->drop.Step(drop_port);
    else if (unit->homing) StepHome(*unit);
    else if (unit->walk.Busy()) unit->walk.Step(port);
    else if (port.moving()) port.stop();
    self = nullptr;
}

// 預かれる住民と預かっている住民を、自分に近い順に並べる。
struct Candidate { std::uintptr_t object, module; Unit *unit; float distance; };
// 遠くにいて、見えない時の簡単な動きをしている住民も入れる。
unsigned Collect(Candidate *out, unsigned max) {
    std::array<float, 3> own;
    if (!player::Position(own)) return 0;
    unsigned count = 0;
    EachActor([&](std::uintptr_t object) {
        const auto base = ModuleOf(object);
        if (!base) return false;
        const auto control = object + Control;
        auto *unit = UnitOf(object);
        const auto kind = At<const std::uint8_t>(control, ControlKind);
        if (unit ? unit->releasing : (At<const std::uintptr_t>(control, ControlActor) != object || (kind != 0 && kind != KindAway) ||
                                      RowOf(object) != base + NormalRow + sizeof(Row) * kind)) return false; // 普段のふるまいの住民だけ。会話や行事の途中は預からない
        if (!Owned(object)) return false;
        const float x = At<const float>(object, ActorPosition) - own[0], z = At<const float>(object, ActorPosition + 8) - own[2];
        if (count < max) out[count++] = {object, base, unit, x * x + z * z};
        return count == max;
    });
    std::sort(out, out + count, [](const Candidate &a, const Candidate &b) { return a.distance < b.distance; });
    return count;
}
Unit *Borrow(const Candidate &from) {
    if (from.unit) return from.unit;
    for (auto &u : units) if (!u.actor) {
        u = {};
        u.actor = from.object;
        u.module = from.module;
        u.id = At<const std::uint32_t>(from.object, ActorId);
        u.asleep = At<const std::uint8_t>(from.object + Control, ControlKind) == KindAway;
        ClearRoute(u.actor); // 前の目的を残すと、途中で手放した時に、こちらの経路をその目的のまま続けてしまう
        RowOf(u.actor) = reinterpret_cast<std::uintptr_t>(&own_row);
        return &u;
    }
    return nullptr;
}
// 対象の住民へ順に頼む。「近く」は 1 人だけで、止めている住民がいればその中から選ぶ。頼んだ人数を返す。
template <class Ready, class Start> unsigned Assign(Ready ready, Start start) {
    Candidate list[MaxUnits];
    const unsigned count = Collect(list, MaxUnits);
    unsigned done = 0;
    for (const bool kept_only : {true, false}) {
        if (target == Target::All && kept_only) continue;
        for (unsigned i = 0; i < count; ++i) {
            if ((kept_only && (!list[i].unit || !list[i].unit->kept)) || !ready(list[i])) continue;
            auto *unit = Borrow(list[i]);
            if (!unit) continue;
            start(*unit);
            ++done;
            if (target == Target::Near) return done;
        }
    }
    return done;
}
void CollectBodies() {
    body_count = 0;
    bool any = false;
    for (const auto &u : units) any = any || u.actor;
    if (!any) return;
    EachActor([](std::uintptr_t object) {
        if (ModuleOf(object)) bodies[body_count++] = {object, ToCell(&At<const float>(object, ActorPosition)), At<const std::uint8_t>(object, ActionKind) == 0};
        return body_count == MaxBodies;
    });
}
bool Working(const Unit &u) { return u.chop.Busy() || u.dig.Busy() || u.drop.Busy() || u.dropping || u.count || u.order_count || u.homing; }
bool Idle(const Candidate &c) { return !c.unit || !Working(*c.unit); }
bool Far(const Candidate &c) { return !c.unit && At<const std::uint8_t>(c.object + Control, ControlKind) == KindAway; }
void Begin(Unit &u, const Order &order) {
    if (u.walking) Finish(walks, 0, Event::Arrived, Event::None);
    u.walk.Cancel();
    u.refused_count = 0;
    Seek(u);
    u.walking = order.work == Work::Walk;
    u.spot = order.spot;
    switch (order.work) {
    case Work::Walk: u.walk.Begin(order.to); break;
    case Work::Chop: u.chopping = true; u.chop.Begin(); break;
    case Work::Dig: u.digging = true; u.dig.Begin(); break;
    }
}
// 手が空いていればすぐ始め、仕事中なら順番待ちに入れる。
void Give(Unit &u, const Order &order) {
    ++(order.work == Work::Walk ? walks : order.work == Work::Chop ? chops : digs).running;
    if (!Working(u)) return Begin(u, order);
    u.orders[(u.order_first + u.order_count++) % MaxOrders] = order;
}
// 木や掘る物の仕事を配る。「近く」は 1 人だけ、「全員」は ready の全員に start(住民, 頼み) を呼ぶ。
// 「近く」で選ぶ順: 止めている住民、見えている住民、待っている仕事の少ない住民、その中で一番近い住民。
// 近さの基準がプレイヤーなら、プレイヤーに近い物を先に決め、その物に近い住民へ配る。どの物を受け持つかは、始めた後に NextTarget が決め直す。
template <class Ready, class Start> bool Deal(Work work, Ready ready, Start start) {
    Candidate list[MaxUnits];
    unsigned count = Collect(list, MaxUnits);
    count = unsigned(std::remove_if(list, list + count, [&](const Candidate &c) { return !ready(c); }) - list);
    if (!count) return false;
    const bool one = target == Target::Near;
    const Spot spot = PlayerSpot();
    Cell targets[MaxUnits];
    unsigned target_count = 0;
    if (near_from == NearFrom::Player && spot.known) target_count = NearestTo(spot.at, targets, one ? 1 : count, work == Work::Chop ? Choppable : Diggable);
    const auto rank = [&](unsigned i, int near) {
        const auto *u = list[i].unit;
        const int waiting = u && Working(*u) ? int(1 + u->order_count + u->count) : 0;
        return (one && !(u && u->kept) ? 1 << 20 : 0) + (Far(list[i]) ? 1 << 19 : 0) + (waiting << 10) + near;
    };
    const auto give = [&](unsigned i, const Order &order) { if (auto *unit = Borrow(list[i])) start(*unit, order); };
    if (target_count) { // 行 = 物、列 = 住民
        int result[MaxUnits];
        match.Solve(target_count, count, [&](unsigned row, unsigned column) -> long long {
            return rank(column, Steps(targets[row], ToCell(&At<const float>(list[column].object, ActorPosition))));
        }, result);
        for (unsigned n = 0; n < target_count; ++n) if (result[n] >= 0) give(unsigned(result[n]), {work, targets[n], spot, true});
        return true;
    }
    if (!one && near_from == NearFrom::Villager) {
        for (unsigned i = 0; i < count; ++i) give(i, {work, {}, spot});
        return true;
    }
    unsigned best = 0; // 近くに物が無い時も、1 人に頼んで、無い事を知らせる
    for (unsigned i = 1; i < count; ++i) if (rank(i, int(i)) < rank(best, int(best))) best = i;
    give(best, {work, {}, spot});
    return true;
}
bool GiveNear(Work work) {
    return Deal(work, [](const Candidate &c) { return !c.unit || (!c.unit->homing && c.unit->order_count < MaxOrders); }, Give);
}
bool Resting(std::uint32_t id) {
    for (const auto &rest : rests) if (rest.frames && rest.id == id) return true;
    return false;
}
void LetRest(std::uint32_t id) {
    auto *slot = &rests[0];
    for (auto &rest : rests) if (rest.frames < slot->frames) slot = &rest;
    *slot = {id, RestFrames};
}
void StepKeep() {
    for (auto &rest : rests) if (rest.frames) --rest.frames;
    if (!keep_chopping || ++scan_frames < ScanEvery) return;
    scan_frames = 0;
    if (target == Target::Near) for (const auto &u : units) if (u.keeping) return;
    Deal(Work::Chop, [](const Candidate &c) { return Idle(c) && !Resting(At<const std::uint32_t>(c.object, ActorId)); }, [](Unit &u, const Order &) {
        if (u.walking) { Finish(walks, 0, Event::Arrived, Event::None); u.walking = false; }
        u.walk.Cancel();
        u.spot = {}; // 1 本ごとに、その時のプレイヤーの所から探す
        u.refused_count = 0;
        Seek(u);
        u.keeping = true;
        u.chop.Begin(true);
    });
}
Event ChopEvent(Chop::State state) {
    switch (state) {
    case Chop::State::NoTree: return Event::NoTree;
    case Chop::State::NoPath: return Event::TreeNoPath;
    default: return Event::ChopFailed;
    }
}
// ---- 預かった「このマスへ置く」 ----
Growth GrowthFor(ItemWord item) {
    return GrowthOf(item, [](unsigned id) {
        alignas(4) const ItemWord word{std::uint16_t(id), 0};
        const auto row = static_cast<std::uintptr_t>(reinterpret_cast<int (*)(const ItemWord *)>(Item_GetFieldObjDef_addr)(&word));
        return row ? Species{At<const std::uint16_t>(row, 6), At<const std::uint16_t>(row, 8), At<const std::uint8_t>(row, 10)} : Species{};
    });
}
bool Outdoors() { return reinterpret_cast<int (*)(unsigned, int)>(Room_HasFlags_addr)(OutdoorRoom, Room()) != 0; }
std::uint32_t &PlanWord(Cell cell) { return planned_cells[cell.y][cell.x / 32]; }
Plan *PlanAt(Cell cell) {
    if (!OnMap(cell) || !(PlanWord(cell) >> (cell.x & 31) & 1u)) return nullptr;
    for (unsigned i = 0; i < plan_count; ++i) if (plans[i].cell() == cell) return &plans[i];
    return nullptr;
}
void AddPlan(Cell cell, std::uint32_t item) {
    plans[plan_count++] = {std::int8_t(cell.x), std::int8_t(cell.y), item};
    PlanWord(cell) |= 1u << (cell.x & 31);
}
void RemovePlan(Plan &plan) {
    PlanWord(plan.cell()) &= ~(1u << (plan.x & 31));
    plan = plans[--plan_count];
}
void ClearPlans() {
    plan_count = 0;
    std::memset(planned_cells, 0, sizeof(planned_cells));
}
Unit *Planner(Cell cell) {
    for (auto &u : units) if (u.actor && u.count && u.jobs[u.first].planned && u.jobs[u.first].want == cell) return &u;
    return nullptr;
}
bool AnyPlanner() {
    for (const auto &u : units) if (u.actor && u.count && u.jobs[u.first].planned) return true;
    return false;
}
bool Open(const Plan &plan) { return !plan.wait && !plan.placed && !Planner(plan.cell()); }
bool AnyOpenPlan() {
    for (unsigned i = 0; i < plan_count; ++i) if (Open(plans[i])) return true;
    return false;
}
// 今頼める物のうち、here に近い物。
unsigned NearPlans(Cell here, const Plan **out, unsigned max) {
    unsigned count = 0;
    for (unsigned i = 0; i < plan_count; ++i) {
        const int distance = Steps(plans[i].cell(), here);
        if ((count == max && distance >= Steps(out[count - 1]->cell(), here)) || !Open(plans[i])) continue;
        unsigned at = count < max ? count++ : count - 1;
        for (; at && Steps(out[at - 1]->cell(), here) > distance; --at) out[at] = out[at - 1];
        out[at] = &plans[i];
    }
    return count;
}
// 置く仕事を渡す。渡す相手は、置く仕事を持っていない住民だけ。best が無ければ、一番近い物。
bool GivePlan(Unit &u, const Plan *best = nullptr) {
    if (!plan_count || u.count || u.homing || (target == Target::Near && AnyPlanner())) return false;
    if (!best && !NearPlans(ToCell(&At<const float>(u.actor, ActorPosition)), &best, 1)) return false;
    Job job;
    job.item = job.show = UnpackItem(best->item);
    job.kind = PlaceGrow;
    job.want = best->cell();
    job.planned = true;
    if (grow_wired) job.growth = GrowthFor(job.item);
    u.jobs[(u.first + u.count++) % MaxJobs] = job;
    return true;
}
void PlaceNow(Plan &plan) {
    // 途中でやめた時に残った穴や苗は、置き換える。ほかの人が置いた物は残す。
    const auto *left = ItemAt(plan.cell());
    const auto id = left ? left->id & 0x7FFF : 0;
    const auto growth = grow_wired ? GrowthFor(UnpackItem(plan.item)) : Growth{};
    if (left && (id == HoleItem || (growth.known && id == growth.first.id))) field_items::Put(plan.x, plan.y, plan.item);
    else if (left && (id == ItemWord{}.id)) field_items::Put(plan.x, plan.y, plan.item);
    RemovePlan(plan);
}
void SettlePlan(const Job &job, bool placed) {
    if (job.unwanted) { field_items::Erase(job.want.x, job.want.y); return; }
    auto *plan = PlanAt(job.want);
    if (!plan) return;
    if (placed) { plan->placed = true; plan->wait = PlanSettle; }
    else if (Occupied(job.want)) plan->wait = PlanWait; // 空くまで待つ。回数には入れない
    else if (++plan->tries >= PlanTries) PlaceNow(*plan); // 海の沖など、投げても届かない所。置いた物として見せているので、直接置く
    else plan->wait = PlanWait;
}
void StepPlans() {
    if (!plan_count) return;
    if (!Outdoors()) {
        Post(Event::PlansLost, plan_count);
        ClearPlans();
        return;
    }
    for (unsigned i = plan_count; i--;) {
        if (plans[i].wait) --plans[i].wait;
        if (!plans[i].placed) continue;
        if (const auto *item = ItemAt(plans[i].cell()); (!plans[i].wait || (item && (item->id & 0x7FFF) != ItemWord{}.id))) RemovePlan(plans[i]);
    }
    if (!plan_count) return;
    bool working = false;
    for (const auto &u : units) working = working || (u.actor && !u.homing && Working(u));
    plan_alone = working ? 0 : plan_alone + 1;
    if (plan_alone > PlanAlone) return PlaceNow(plans[0]); // 1 フレームに 1 つ
    if (scan_plans++ % 8) return;
    if (target == Target::Near && AnyPlanner()) return;
    // 切り続けている住民は、切るのをやめて置きに行く。
    const auto ready = [](const Candidate &c) { return AnyOpenPlan() && (Idle(c) || (c.unit->keeping && !c.unit->count && !c.unit->order_count)); };
    if (target == Target::Near) { Assign(ready, [](Unit &u) { GivePlan(u); }); return; }
    // 何人もいる時は、歩数の合計が一番短い組み合わせで分ける。
    Candidate list[MaxUnits];
    unsigned count = Collect(list, MaxUnits), pooled = 0;
    count = unsigned(std::remove_if(list, list + count, [&](const Candidate &c) { return !ready(c); }) - list);
    static const Plan *near[MaxUnits * MaxUnits];
    Cell at[MaxUnits];
    for (unsigned i = 0; i < count; ++i) {
        at[i] = ToCell(&At<const float>(list[i].object, ActorPosition));
        const Plan *own[MaxUnits];
        const unsigned found = NearPlans(at[i], own, count);
        for (unsigned k = 0; k < found; ++k) if (std::find(near, near + pooled, own[k]) == near + pooled) near[pooled++] = own[k];
    }
    int result[MaxUnits];
    match.Solve(count, pooled, [&](unsigned row, unsigned column) -> long long { return Steps(near[column]->cell(), at[row]); }, result);
    for (unsigned i = 0; i < count; ++i) if (result[i] >= 0) if (auto *u = Borrow(list[i])) GivePlan(*u, near[result[i]]);
}
void StepUnit(Unit &u) {
    const bool alive = Alive(u);
    if (!alive || !Ours(u)) { // 表の差し替えはもう無い。持ち物の指す先だけは、住民が残っていれば戻す
        if (alive) RestoreHeld(u);
        Forget(u); // 止めていたなら、項目が理由を知らせる
        return;
    }
    if (u.releasing) {
        if (++u.release_frames > ReleaseWait) { Restore(u); Forget(u); }
        return;
    }
    if (!Owned(u.actor)) { // 相手が話しかけたなど。こちらの表は書き直されないので、自分で放す
        ReleaseUnit(u, Event::Lost);
        return;
    }
    if ((u.chopping || u.keeping) && !u.chop.Busy()) {
        if (u.chopping) Finish(chops, u.chop.Count(), Event::Felled, ChopEvent(u.chop.Get()));
        else if (!u.count) LetRest(u.id);
        u.chopping = u.keeping = false;
        u.chop.Cancel();
    }
    if (u.digging && !u.dig.Busy()) {
        const auto state = u.dig.Get();
        Finish(digs, state == Dig::State::Done, Event::Dug,
               state == Dig::State::NoTarget ? Event::NoTarget : state == Dig::State::NoPath ? Event::TargetNoPath : Event::DigFailed);
        u.digging = false;
        u.dig.Cancel();
    }
    if (u.walking && !u.walk.Busy()) {
        Finish(walks, u.walk.Get() == Walk::State::Arrived, Event::Arrived,
               u.walk.Get() == Walk::State::NoPath ? Event::NoPath : Event::Stuck);
        u.walking = false;
    }
    if (u.dropping && !u.drop.Busy()) {
        if (auto &job = u.jobs[u.first]; u.drop.Get() == Drop::State::NoPlace && job.growth.known) { // 植えられる所が無い。そのまま置く
            job.growth = {};
            u.drop.Begin(job.want, job.planned);
            return;
        }
        const bool placed = u.drop.Get() == Drop::State::Placed;
        if (!placed && !u.jobs[u.first].planned) Post(Event::NoPlace);
        Leave(std::exchange(u.slot, -1), false, {});
        reinterpret_cast<void (*)(std::uintptr_t)>(ClearGaze)(u.actor);
        u.drop.Cancel();
        u.dropping = u.throwing = false;
        u.first = (u.first + 1) % MaxJobs;
        --u.count;
        if (const Job &job = u.jobs[(u.first + MaxJobs - 1) % MaxJobs]; job.planned) SettlePlan(job, placed);
    }
    if (!Working(u) && !u.walk.Busy()) GivePlan(u); // 放す前に、続けて次の物を渡す
    if (u.count && !u.dropping) {
        if (u.keeping) u.chop.Stop(); // 切るのをやめて、先に置きに行く。済んだらまた切る
        if (!u.chop.Busy() && !u.dig.Busy() && !u.walk.Busy()) {
            u.drop.Begin(u.jobs[u.first].want, u.jobs[u.first].planned);
            u.dropping = true;
        }
    }
    if (u.order_count && !u.homing) {
        if (u.keeping) u.chop.Stop();
        if (!u.count && !u.chop.Busy() && !u.dig.Busy() && !u.walk.Busy()) {
            const Order order = u.orders[u.order_first];
            u.order_first = (u.order_first + 1) % MaxOrders;
            --u.order_count;
            Begin(u, order);
        }
    }
    if (!u.kept && !Working(u) && !u.walk.Busy()) ReleaseUnit(u);
}

// ---- 持ち物の画面 ----
AcnlPlayerInventoryFinanceF010 *CurrentPlayer() {
    const auto address = reinterpret_cast<std::uintptr_t>(reinterpret_cast<void *(*)()>(Save_GetCurrentPlayer_addr)());
    return memory::IsHeapPointer(address) ? reinterpret_cast<AcnlPlayerInventoryFinanceF010 *>(address) : nullptr;
}
bool AnyVillager() {
    bool any = false;
    EachActor([&](std::uintptr_t object) { return any = ModuleOf(object) != 0; });
    return any;
}
// 持ち物の枠の品を地面へ置こうとした。住民に頼む（頼める人がいなくても、プレイヤーには落とさせない）なら true。
// placing: ゲームが「そのまま置く」と決めた後。置けない品の判定を外すチートが使われていても、決まったとおりに引き受ける。
bool TakeDrop(unsigned slot, bool placing = false) {
    if (!drop_on || slot >= PocketSlots || !Outdoors() || !AnyVillager()) return false;
    auto *player = CurrentPlayer();
    if (!player) return false;
    alignas(4) ItemWord item;
    std::memcpy(static_cast<void *>(&item), &player->pocket[slot], sizeof(item));
    if ((item.id & 0x7FFF) == ItemWord{}.id) return false;
    Job job;
    job.item = job.show = item;
    const int wrapped = player->pocket_flags[slot];
    if (placing || reinterpret_cast<int (*)(int, const ItemWord *, int)>(CanPlaceItem)(0, &item, wrapped)) {
        job.kind = PlaceGrow;
        if ((item.id & 0x7FFF) == Firework) job.item = {PlacedFirework, 0};
    } else {
        alignas(4) ItemWord planted; // 種は花、苗は木になる。それ以外の品は、ゲームに任せる
        if (wrapped || !reinterpret_cast<int (*)(const ItemWord *, ItemWord *)>(ToPlanted)(&item, &planted)) return false;
        job.kind = PlacePlant;
        job.item = planted;
    }
    job.item = drop::ApplyFlags(job.item, drop::Flags());
    if (grow_wired && !wrapped) job.growth = GrowthFor(job.item);
    // プレイヤーなら落としたマス。空いていなければ足元から探す。
    int x = 0, y = 0;
    alignas(4) std::uint8_t inside[4]{};
    std::array<float, 3> own;
    if (reinterpret_cast<int (*)(int *, int *, std::uint8_t *, int, int)>(FindTarget)(&x, &y, inside, PlaceMode(job), 0) && !inside[0]) job.want = {x, y};
    else if (player::Position(own)) job.want = ToCell(own.data());
    else return false;
    const auto push = [&](Unit &u) { u.jobs[(u.first + u.count++) % MaxJobs] = job; };
    const bool given = (target == Target::Near && Assign([](const Candidate &c) { return Idle(c) && !Far(c); }, push)) || // 手の空いた人がいれば、その人に
                       (target == Target::Near && Assign([](const Candidate &c) { return c.unit && c.unit->count < MaxJobs && !c.unit->homing; }, push)) ||
                       Assign([](const Candidate &c) { return !c.unit || (c.unit->count < MaxJobs && !c.unit->homing); }, push);
    if (!given) Post(Event::NoVillager);
    return true;
}
bool Accept(BsMenuItem *screen, unsigned slot, bool placing) {
    if (!TakeDrop(slot, placing)) return false;
    // 掴んだ品を元の枠へ戻し、入力待ちにする。落とせなかった時の案内を閉じた後と同じ。
    reinterpret_cast<void (*)(void *, int, unsigned)>(DragIconControl_FinishDrag_addr)(&screen->drag_icon_control, 1, IconSound);
    reinterpret_cast<unsigned (*)(void *, unsigned, int)>(BsMenuItem_ChangeState_addr)(&screen->state_vtbl, BsMenuItem_WaitInput_Calc_addr, 0);
    return true;
}
bool GroundDrop(BsMenuItem *screen, unsigned slot) { return Accept(screen, slot, false); }
// 選択の窓の「じめんにおく」と「うえる」。引いて落とした時は、持ち物の画面の入力待ちのフックから来る。
template <bool Placing> __attribute__((noinline)) int Selected(BsMenuItem *screen) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (screen == ActivePocketScreen() && Accept(screen, unsigned(screen->selected_slot), Placing)) return 0;
    return hook.OriginalFunction<int>(screen);
}
// 「その場で大きくなって出る」演出の入口。自分の側では、住民の手元から飛ばす演出に替える。
__attribute__((noinline)) int Grow(const ItemWord *item, int x, int y, int quiet) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    for (auto &u : units) if (u.throwing && u.drop.Target() == Cell{x, y} && Alive(u)) {
        const float *at = &At<const float>(u.actor, ActorPosition);
        alignas(4) float from[3] = {at[0], at[1] + HandHeight, at[2]};
        // 第 5 引数はスタック、大きさは小数の引数。
        const int made = reinterpret_cast<int (*)(const ItemWord *, int, int, int, const float *, float)>(ThrowEffect)(item, x, y, 0, from, 1.0f);
        if (made) {
            u.throwing = false;
            reinterpret_cast<void (*)(std::uintptr_t, std::uint32_t)>(PlaySound)(u.actor + Voice, DropSound);
        }
        return made;
    }
    return hook.OriginalFunction<int>(item, x, y, quiet);
}
// 置く頼みの種別「その場で大きくなって出る」は、模様を貼る時の音が鳴る。自分の住民が置く時は鳴らさず、落とす音を住民の所で鳴らす。
__attribute__((noinline)) std::uintptr_t FindSource(int player) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (player == reinterpret_cast<vc_A_GETONLINEPLAYERINDEX_t>(vc_A_GETONLINEPLAYERINDEX_addr)())
        for (const auto &u : units) if (u.throwing || u.planting) return 0; // 0 なら、呼び手は鳴らさない
    return hook.OriginalFunction<std::uintptr_t>(player);
}
const HookSpec hooks[] = {
    {{SoundSource, 32, 0xB63F4785}, reinterpret_cast<std::uintptr_t>(FindSource), HookKind::Mitm},
    {{PlaceSelected, 32, 0xA35A68EB}, reinterpret_cast<std::uintptr_t>(Selected<true>), HookKind::Mitm},
    {{PlantSelected, 32, 0xDE32AD3E}, reinterpret_cast<std::uintptr_t>(Selected<false>), HookKind::Mitm},
    {{GrowEffect, 32, 0x9A7857FA}, reinterpret_cast<std::uintptr_t>(Grow), HookKind::Mitm},
};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

Result Wire() {
    wired = VerifyNative(Checks) && VerifyNative(NetChecks);
    chop_wired = wired && VerifyNative(ChopChecks) && VerifyNative(ShareChecks);
    share_wired = chop_wired;
    drop_wired = chop_wired && VerifyNative(DropChecks) && batch.Wire() == Result::Ok;
    if (drop_wired) pocket_trash::SetGroundDrop(GroundDrop);
    home_wired = wired && VerifyNative(HomeChecks);
    dig_wired = chop_wired && VerifyNative(DigChecks);
    grow_wired = drop_wired && dig_wired && VerifyNative(GrowChecks);
    return wired ? Result::Ok : Result::Unsupported;
}
bool OtherSideLeads() { return wired && !clock::Offline() && !reinterpret_cast<int (*)()>(RoomLeader)(); }
void SetNearFrom(NearFrom value) { near_from = value; }
void SetTarget(Target value) {
    target = value;
    if (value == Target::All || !keep_chopping) return;
    // 切り続けているのが何人もいれば、1 人だけ残す。止めている住民、近い住民の順に選ぶ。
    Candidate list[MaxUnits];
    const unsigned count = Collect(list, MaxUnits);
    Unit *stay = nullptr;
    for (const bool kept_only : {true, false})
        for (unsigned i = 0; i < count && !stay; ++i)
            if (auto *u = list[i].unit; u && u->keeping && (u->kept || !kept_only)) stay = u;
    for (auto &u : units) if (u.keeping && &u != stay) u.chop.Stop();
}
bool Outside() { return Outdoors(); }
bool Holding() {
    for (const auto &u : units) if (u.kept && !u.releasing) return true;
    return false;
}
Result Hold() {
    if (!wired) return Result::Unsupported;
    return Assign([](const Candidate &) { return true; }, [](Unit &u) { u.kept = true; }) ? Result::Ok : Result::NotReady;
}
void Release() {
    for (auto &u : units) {
        if (!u.kept) continue;
        u.kept = false;
        if (!u.keeping && !u.count) ReleaseUnit(u);
    }
}
Result WalkTo(const std::array<float, 3> &position) {
    const Cell to = ToCell(position.data());
    if (!OnMap(to)) return Result::Failed; // 行き先の欄は符号付き 8 ビット
    unsigned count = 0;
    int next = 1;
    for (auto &u : units) {
        if (!u.kept || u.releasing || u.homing || u.order_count == MaxOrders) continue;
        self = &u;
        Cell cell = to; // 1 人目は言われたマスへ、2 人目からは空いている近くの別のマスへ
        while (count && next < CellsWithin(Drop::Rings))
            if (cell = Nearby(to, next++); OnMap(cell) && Free(cell) && !Claimed(cell)) break;
        self = nullptr;
        Give(u, {Work::Walk, cell, {}});
        ++count;
    }
    return count ? Result::Ok : Result::NotReady;
}
Result ChopTree() { return !chop_wired ? Result::Unsupported : GiveNear(Work::Chop) ? Result::Ok : Result::NotReady; }
Result DigNearby() { return !dig_wired ? Result::Unsupported : GiveNear(Work::Dig) ? Result::Ok : Result::NotReady; }
Result KeepChopping(bool on) {
    if (on && !chop_wired) return Result::Unsupported;
    keep_chopping = on;
    scan_frames = ScanEvery;
    for (auto &rest : rests) rest = {};
    if (!on) for (auto &u : units) if (u.keeping) u.chop.Stop();
    return Result::Ok;
}
bool KeepingChopping() { return keep_chopping; }
Result DropForPlayer(bool on) {
    if (on && !drop_wired) return Result::Unsupported;
    drop_on = on; // 頼み済みの分は、OFF にしても最後まで置く
    return Result::Ok;
}
bool DroppingForPlayer() { return drop_on; }
bool PlaceFor(int x, int y, std::uint32_t item) {
    constexpr std::uint16_t MyDesign = 0x9D; // 模様の番号が要るので、住民には置けない
    if (!drop_on || (item & 0x7FFF) == MyDesign || !OnMap({x, y}) || PlanAt({x, y}) || plan_count == MaxPlans || !Outdoors()) return false;
    if (Candidate any[1]; !plan_count && !Collect(any, 1)) return false;
    AddPlan({x, y}, item);
    return true;
}
bool Planned(int x, int y, std::uint32_t &value) {
    const auto *plan = PlanAt({x, y});
    if (plan) value = plan->item;
    return plan != nullptr;
}
bool Unplan(int x, int y) {
    auto *plan = PlanAt({x, y});
    if (!plan) return false;
    RemovePlan(*plan);
    if (auto *u = Planner({x, y})) {
        if (u->drop.Untouched()) { // 仕事ごと取り下げる
            u->drop.Cancel();
            u->dropping = false;
            u->first = (u->first + 1) % MaxJobs;
            --u->count;
        } else u->jobs[u->first].unwanted = true; // 途中では止められないので、済んでから消す
    }
    return true;
}
Result Gather(unsigned &count) {
    count = 0;
    if (!chop_wired) return Result::Unsupported;
    std::array<float, 3> own;
    if (!player::Position(own)) return Result::NotReady;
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
                if (OnMap(out) && Free(out)) return true;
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
        if (const auto *unit = UnitOf(object); unit && (unit->releasing || unit->walk.Busy() || Working(*unit))) return false;
        if (!Owned(object)) return false;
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
// 扉の動きなしで、家の前へ出す。家の前が誰の画面にも入っていない時に、ゲームが行う事と同じ。そこに誰かが立っていれば出さない。
bool ComeOutNow(std::uintptr_t object, std::uintptr_t module, std::uintptr_t data) {
    const auto control = object + Control, route = object + Route;
    alignas(4) float front[3];
    reinterpret_cast<int (*)(float *, std::uintptr_t, int)>(module + HomePosition)(front, object, 1);
    if (const Cell cell = ToCell(front); reinterpret_cast<int (*)(int, int)>(PlayerOnCell)(cell.x, cell.y)) return false;
    // 前の経路と行き先を空にする。値と順は、ゲームが家から出す時と同じ。
    At<std::uint32_t>(route, RouteEnd) = At<const std::uint32_t>(route, RouteFirst);
    if (At<const std::uint8_t>(route, RouteWide)) At<std::uint32_t>(route, RouteLeft) = 0;
    At<std::uint32_t>(route, RouteStep) = 0;
    const std::uint32_t goal[4] = {std::uint32_t(object), 0, 0xFFFFFFFF, 0xFFFFFFFF};
    std::memcpy(reinterpret_cast<void *>(object + GoalData), goal, sizeof(goal));
    At<std::uint8_t>(object, RouteActive) = 0;
    At<std::uint8_t>(object, Purpose) = PurposeEmpty;
    At<std::uint8_t>(object, GoalX) = At<std::uint8_t>(object, GoalY) = 0xFF;
    At<std::uint8_t>(object, GoalY + 1) = 0;
    reinterpret_cast<int (*)(std::uintptr_t, int)>(TidyHome)(data, 1);
    const std::uint32_t none[2] = {0xFFFFFFFF, 0x7FFFFFFF}; // 「この時刻までは出ない」を無しにする
    std::memcpy(reinterpret_cast<void *>(data + HomeUntil), none, sizeof(none));
    const auto number = At<const std::uint32_t>(object, Number);
    reinterpret_cast<int (*)(std::uintptr_t, int)>(SetPlace + Thumb)(data, 0);
    reinterpret_cast<int (*)(int, int, int)>(HouseLight)(int(number), 1, 0);
    alignas(4) const std::uint8_t notice[4] = {std::uint8_t(number), NoticeOut};
    reinterpret_cast<int (*)(unsigned, const void *)>(TellPlace)(Everyone, notice);
    reinterpret_cast<int (*)(std::uintptr_t, int, const float *, unsigned)>(At<const std::uint32_t>(At<const std::uint32_t>(object, 0), MoveSlot))(object, 8, front, 0);
    reinterpret_cast<void (*)(std::uintptr_t, int)>(module + PlanNext)(control, 0);
    reinterpret_cast<void (*)(std::uintptr_t, unsigned)>(module + ChangeKind)(control, KindAway); // 見えていれば、次の更新で普段の動きになる
    reinterpret_cast<void (*)(std::uintptr_t)>(module + StopTalk)(object);
    return true;
}
Result SendOut(unsigned &count) {
    count = 0;
    if (!wired) return Result::Unsupported;
    EachActor([&](std::uintptr_t object) {
        const auto control = object + Control;
        if (!ModuleOf(object) || At<const std::uintptr_t>(control, ControlActor) != object ||
            At<const std::uint8_t>(control, ControlKind) != KindHome || At<const std::uint8_t>(control, DoorWait) || !Owned(object)) return false;
        const auto data = At<const std::uintptr_t>(object, SaveData);
        if (!data || !memory::Readable(data + Place, 1)) return false;
        auto &place = At<std::uint8_t>(data, Place);
        if (place != PlaceHome && place != PlaceHomeLate) return false; // 店などにいる
        if (home_wired && !clock::Offline()) { // 通信中は、家の前が誰かの画面に入っていると、ゲームは扉を開けずに待ち続ける
            count += ComeOutNow(object, ModuleOf(object), data);
            return false;
        }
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
Result SendHome(unsigned &count) {
    count = 0;
    if (!home_wired) return Result::Unsupported;
    count = Assign([](const Candidate &c) { return !c.unit || !c.unit->homing; }, [](Unit &u) {
        RestoreHeld(u);
        TellOwnItem(u);
        DropWork(u, Event::None);
        u.kept = false;
        u.homing = true;
        u.door_wait = 0;
        u.away = u.asleep;
        if (u.away) return;
        alignas(4) float front[3];
        reinterpret_cast<int (*)(float *, std::uintptr_t, int)>(u.module + HomePosition)(front, u.actor, 1);
        u.walk.Begin(ToCell(front));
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
void Step() {
    WatchComingOut(false);
    SettleLefts();
    CollectBodies();
    for (auto &u : units) if (u.actor) StepUnit(u);
    StepSurvey();
    solved = false;
    StepPlans();
    StepKeep();
}
bool Take(Note &note) {
    if (!note_count) return false;
    note = notes[0];
    std::copy(notes + 1, notes + note_count, notes);
    --note_count;
    return true;
}
void Shutdown() {
    pocket_trash::SetGroundDrop(nullptr);
    batch.Shutdown();
    keep_chopping = drop_on = false;
    ClearPlans();
    // 表が gohan のメモリを指したまま終わると、次の更新で落ちる。
    for (auto &u : units) {
        if (!u.actor) continue;
        if (Alive(u)) {
            if (Ours(u)) Restore(u);
            else RestoreHeld(u);
        }
        u.told = NoNumber; // ゲームを止めている間は、相手へ知らせを送れない
        Forget(u);
    }
    WatchComingOut(true);
    SettleLefts();
    note_count = 0;
    wired = chop_wired = share_wired = drop_wired = home_wired = dig_wired = grow_wired = false;
}
} // namespace gohan::game::villager
#endif
