#include "game/player_clone.hpp"
#include "game/hook_batch.hpp"
#include "game/player_banks.hpp"
#include "game/player_clone_draw.hpp"
#include <memory>
#include <new>

namespace gohan::game::player_clone {
namespace {
using namespace player_banks;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr unsigned CreateLimit = 300; // 10 秒で作り終わらなければ諦める
constexpr unsigned QuietFrames = 4;   // 積むのをやめてから片付けるまで（描いている途中の参照を残さない）
constexpr int AnyPlayer = 4;          // 人形（通信のプレイヤーでない）の番号

// 体 1 つが借りる枠と、返す順。顔と体は片付け方が違うので別。
struct Part { Bank bank; BankHandle PlayerModel::*handle; };
constexpr Part Parts[] = {{&PlayerPartBanks::bank_60624, &PlayerModel::part_404}, {&PlayerPartBanks::bank_51872, &PlayerModel::part_396}, {&PlayerPartBanks::bank_47376, &PlayerModel::part_388},
                          {&PlayerPartBanks::bank_39016, &PlayerModel::part_380}, {&PlayerPartBanks::bank_30348, &PlayerModel::part_372}, {&PlayerPartBanks::bank_21680, &PlayerModel::part_356},
                          {&PlayerPartBanks::bank_13292, &PlayerModel::part_364}, {&PlayerPartBanks::head, &PlayerModel::head}};
constexpr Part FaceParts[] = {{&PlayerPartBanks::face, &PlayerModel::face_a}, {&PlayerPartBanks::face, &PlayerModel::face_b}};
constexpr Part LateParts[] = {{&PlayerPartBanks::bank_76448, &PlayerModel::part_436}, {&PlayerPartBanks::bank_76448, &PlayerModel::part_428}, {&PlayerPartBanks::bank_76152, &PlayerModel::part_420},
                              {&PlayerPartBanks::bank_76152, &PlayerModel::part_412}};
// 管理役が毎フレーム集める、描く部品の表: 8 本、7 件ずつと、その数。
constexpr unsigned QueueAt = 76768, QueueBytes = 32, Queues = 8, QueueMax = 7, QueueCount = 28;

// 作った時の場所。どれか変わったら片付ける。
struct Place {
    std::uintptr_t manager = 0, scene = 0;
    void *actor = nullptr;
    std::uint8_t room = 0;
    bool operator==(const Place &) const = default;
};
Place Here() {
    return {Manager(), *reinterpret_cast<const std::uintptr_t *>(g_FgobjProc_addr), player::LocalActor(),
            *reinterpret_cast<const g_CurrentRoomId_t *>(g_CurrentRoomId_addr)};
}
Place place;

struct Body {
    alignas(8) PlayerModel model{};
    std::unique_ptr<AcnlPlayerSave> save; // 見た目の元。出ている間ずっと体と頭から読まれる
    bool made = false;
    int face = -1; // 作った時の目の形（体を作る時にしか読まれない）
    unsigned frames = 0;

    // 目の形だけ替えたセーブの写しから作り始める。本物のセーブには書かない。
    bool Begin(int eye_shape) {
        const auto *own = OwnSave();
        if (made || !own) return false;
        save.reset(new (std::nothrow) AcnlPlayerSave(*own));
        if (!save) return false;
        if (eye_shape >= 0) save->look.face = std::uint8_t(eye_shape);
        model = {};
        CALL(PlayerModel_ctor)(&model);
        made = true;
        face = eye_shape;
        frames = 0;
        return true;
    }
    bool CreateStep() { return CALL(PlayerModel_CreateStep)(&model, &save->look, IsBoy(*save), 0, save->mii_mask_flags >> 6 & 1, 0, AnyPlayer) != 0; }
    // 枠を全部返して壊し終えたら true。途中で捨てないこと。
    bool DestroyStep() {
        if (!made) return true;
        bool done = true;
        const auto release = [&](const Part &part) { done = Release(Table(place.manager, part.bank), model.*part.handle) && done; };
        for (const auto &part : Parts) release(part);
        for (const auto &part : FaceParts) CancelFace(Table(place.manager, part.bank), model.*part.handle);
        for (const auto &part : FaceParts) release(part);
        for (const auto &part : LateParts) release(part);
        CALL(HumanModel_DestroyBody)(&model);
        release({&PlayerPartBanks::body, &PlayerModel::body});
        if (!done) return false;
        CALL(PlayerModel_dtor)(&model);
        model = {};
        save.reset();
        made = false;
        return true;
    }
};
// 目の形を替える時は、もう 1 つを裏で作り、できたら入れ替えて古い方を片付ける。
Body bodies[2];
Body *shown = &bodies[0], *spare = &bodies[1];
enum class Spare { Empty, Creating, Retiring } spare_state = Spare::Empty;

enum class Stage { Off, Creating, Live, Destroying, Failed } stage = Stage::Off;
bool wired = false, wanted = false, scene_entered = false;
unsigned frames = 0;
Settings settings;
draw::Parts parts;

bool BanksHaveRoom() {
    struct Need { Bank bank; unsigned count; };
    constexpr Need Needs[] = {{&PlayerPartBanks::body, 1}, {&PlayerPartBanks::face, 2}, {&PlayerPartBanks::head, 1}, {&PlayerPartBanks::bank_13292, 1}, {&PlayerPartBanks::bank_21680, 1}, {&PlayerPartBanks::bank_30348, 1}, {&PlayerPartBanks::bank_39016, 1}, {&PlayerPartBanks::bank_47376, 1}, {&PlayerPartBanks::bank_51872, 1}, {&PlayerPartBanks::bank_60624, 1}, {&PlayerPartBanks::bank_76152, 2}, {&PlayerPartBanks::bank_76448, 2}};
    for (const auto &need : Needs)
        if (const auto *table = Table(place.manager, need.bank); table->used_count + need.count > table->slot_count) return false;
    return true;
}
void Enter(Stage next) {
    stage = next;
    frames = 0;
    if (next != Stage::Live) draw::Clear();
}

void GiveUp() {
    wanted = false;
    Enter(Stage::Destroying);
}

// 選んだ物、無ければ本人の値を、毎フレーム複製へ書く。ゲームの部品の更新が読み直す。
void ApplyLook(PlayerModel &model) {
    const auto &real = Model(place.actor);
    const auto &look = settings.look;
    const auto pick = [](int chosen, unsigned own) { return chosen >= 0 ? unsigned(chosen) : own; };
    model.hair_style = std::uint8_t(look.hair >= 0 ? style::GameHair(look.hair) : real.hair_style);
    model.hair_color = pick(look.hair_color, real.hair_color);
    model.eye_color = pick(look.eye_color, real.eye_color);
    model.tan = int(pick(look.skin, unsigned(real.tan)));
    for (unsigned i = 0; i < 2; ++i) // 帽子と顔の飾り
        model.outfit[i] = settings.hide_head ? *reinterpret_cast<const ItemID *>(g_EmptyItem_addr) : real.outfit[i];
}
void StepSpare() {
    if (spare_state == Spare::Creating) {
        if (spare->CreateStep()) { // このフレームから新しい方を出す
            std::swap(shown, spare);
            spare_state = Spare::Retiring;
            spare->frames = 0;
        } else if (++spare->frames >= CreateLimit) {
            spare_state = Spare::Retiring;
            spare->frames = 0;
        }
    } else if (spare_state == Spare::Retiring && ++spare->frames > QuietFrames && spare->DestroyStep()) spare_state = Spare::Empty;
}
void Queue(void *holder, int scene) { CALL(Scene_SubmitNode)(holder, scene); }
void StepLive() {
    if (Here() != place) return GiveUp(); // 部屋が変わった。枠を返し、開き直すまで作らない
    StepSpare();
    if (settings.look.eye_shape != shown->face && spare_state == Spare::Empty) {
        // 枠の空きが無い（人が多い時など）なら、返してから作り直す。
        if (!BanksHaveRoom() || !spare->Begin(settings.look.eye_shape)) return Enter(Stage::Destroying);
        spare_state = Spare::Creating;
    }
    auto &model = shown->model;
    ApplyLook(model);
    float matrix[12];
    clone_math::Body(settings.pose, matrix);
    CALL(PlayerModel_SetMatrix)(&model, matrix);
    CALL(PlayerModel_UpdateAnims)(&model);
    CALL(PlayerModel_CalcAnim)(&model, 1, 1);
    CALL(PlayerModel_UpdateWorld)(&model);
    // 部品は管理役の表へ積まれる。増えた分が、この体の部品。
    const auto queue = [](unsigned i) { return place.manager + QueueAt + QueueBytes * i; };
    const auto count = [&](unsigned i) { return *reinterpret_cast<const std::uint32_t *>(queue(i) + QueueCount); };
    std::uint32_t before[Queues];
    for (unsigned i = 0; i < Queues; ++i) before[i] = count(i);
    draw::Clear();
    CALL(PlayerModel_UpdateAndQueueParts)(&model);
    parts = {};
    parts.Add(model.body_node);
    for (unsigned i = 0; i < Queues; ++i)
        for (std::uint32_t k = before[i]; k < count(i) && k < QueueMax; ++k) parts.Add(reinterpret_cast<void *const *>(queue(i))[k]);
    // 世界からは遠くて見えないが、骨の行列は Scene の更新が計算するので積んでおく。
    Queue(model.body_node, 0);
    if (*reinterpret_cast<const std::uint8_t *>(g_RenderActiveScene_addr) == 1) // メニューの 3D の間は、世界の Scene が更新されない
        for (unsigned i = 0; i < parts.count; ++i) Queue(parts.holder[i], 1);
    draw::Publish(parts, settings.pose, settings.light, settings.alpha);
}
void StepDestroy() {
    if (++frames <= QuietFrames) return;
    bool done = true;
    for (auto &body : bodies) done = body.DestroyStep() && done; // 場所が変わっていても、作った時の管理役へ返す
    if (!done) return;
    spare_state = Spare::Empty;
    stage = Stage::Off;
}
const CodeCheck checks[] = {{PlayerCloneCall0_addr, PlayerCloneCall0_len, PlayerCloneCall0_crc32}, {PlayerCloneCall1_addr, PlayerCloneCall1_len, PlayerCloneCall1_crc32},
                            {PlayerCloneCall2_addr, PlayerCloneCall2_len, PlayerCloneCall2_crc32}, {PlayerCloneCall3_addr, PlayerCloneCall3_len, PlayerCloneCall3_crc32}};
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    if (!VerifyNative(checks)) return Result::Unsupported;
    const auto result = draw::Wire();
    wired = result == Result::Ok;
    return result;
}
void Show() {
    wanted = wired;
    if (stage == Stage::Failed) stage = Stage::Off;
}
void Hide() { wanted = false; }
void Set(const Settings &value) { settings = value; }
Condition Now() { return {unsigned(stage), wanted, stage == Stage::Failed}; }
bool Ready() { return stage == Stage::Live && draw::LensReady(); }
void Step() {
    if (!wired) return;
    if (!wanted && (stage == Stage::Creating || stage == Stage::Live)) Enter(Stage::Destroying);
    switch (stage) {
    case Stage::Off:
        if (!wanted) return;
        place = Here();
        if (!place.actor || !memory::IsHeapPointer(place.manager) || !place.scene || !BanksHaveRoom() || !shown->Begin(settings.look.eye_shape))
            return Enter(Stage::Failed); // 開き直すまで試さない
        Enter(Stage::Creating);
        [[fallthrough]];
    case Stage::Creating:
        if (Here() != place) return GiveUp(); // 部屋が変わった。枠を返し、開き直すまで作らない
        if (shown->CreateStep()) return Enter(Stage::Live);
        if (++frames >= CreateLimit) GiveUp();
        return;
    case Stage::Live: return StepLive();
    case Stage::Destroying: return StepDestroy();
    case Stage::Failed: return;
    }
}
bool EnterMenuScene() {
    if (scene_entered) return true;
    if (*reinterpret_cast<const std::uint8_t *>(g_RenderActiveScene_addr)) return false;
    CALL(Render_BeginMenuScene)();
    return scene_entered = true;
}
void LeaveMenuScene() {
    if (scene_entered) CALL(Render_EndMenuScene)();
    scene_entered = false;
}
void Shutdown() {
    LeaveMenuScene();
    draw::Shutdown();
    wired = wanted = false; // 体は残す。枠の返却には数フレーム要り、終わる時は管理役ごと消える
}
#undef CALL
} // namespace gohan::game::player_clone
