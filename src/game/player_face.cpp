#include "game/player_face.hpp"
#include "game/player_banks.hpp"

// 頭は 2 つの読み込み先を交互に使い、読み込んだ物の鍵が違えば、もう一方へ読んでから入れ替える。そこで
//   1. 新しい顔の枠を借りて、セーブの見た目から読む
//   2. 頭が指す顔を新しい枠へ替え、今の鍵を壊す → ゲームが自分で頭を読み直して入れ替える
//   3. 入れ替わったら、本人の持ち物を新しい枠にし、古い枠を返す
// 出ている頭と古い顔は入れ替わるまで触らないので、描いたままでよい。
namespace gohan::game::player_face {
namespace {
using namespace player_banks;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
// 頭の枠の中。
constexpr unsigned HeadBuffer = 36, HeadLoading = 60, HeadKeys = 64, HeadKeyBytes = 20, HeadFace[2] = {668, 672};
constexpr std::uint8_t BrokenKey = 0xFE;
constexpr unsigned KickFrames = 30, TimeLimit = 150, QuietFrames = 4;
enum class Stage { Idle, Load, Swap, Release, Abort };
Stage stage = Stage::Idle;
bool wanted = false;
unsigned frames = 0;
std::uintptr_t manager = 0, head = 0;
void *actor = nullptr;
const PlayerLookRecord *look = nullptr;
bool boy = false, pointed = false; // pointed = 頭が新しい枠を指している
unsigned buffer = 0;
struct Side { // 顔は 2 枚（a・b）
    bool used = false;
    BankHandle fresh{}, old{};
    std::uint32_t old_slot = 0; // 頭が元から指していた顔
} sides[2];

template <class T> T &InHead(unsigned offset) { return *reinterpret_cast<T *>(head + offset); }
BankTable *Faces() { return Table(manager, Face); }
BankHandle &Own(unsigned i) {
    auto &model = Model(actor);
    return i ? model.face_b : model.face_a;
}
// 本人の頭と顔が、始めた時のままか（違えば、片付けが始まったか部屋が変わった）。
bool SameOwner() {
    if (Manager() != manager || player::LocalActor() != actor || Model(actor).head.table != Table(manager, Head)) return false;
    for (unsigned i = 0; i < 2; ++i)
        if (sides[i].used && (Own(i).table != sides[i].old.table || Own(i).index != sides[i].old.index)) return false;
    return true;
}
bool ReleaseAll(BankHandle Side::*which) {
    bool done = true;
    for (auto &side : sides) {
        if (!side.used) continue;
        CancelFace(Faces(), side.*which);
        done = Release(Faces(), side.*which) && done;
    }
    return done;
}
void Enter(Stage next) {
    stage = next;
    frames = 0;
}
void Begin() {
    manager = Manager();
    actor = player::LocalActor();
    const auto *save = OwnSave();
    if (!memory::IsHeapPointer(manager) || !actor || !save) return;
    auto *faces = Faces(), *heads = Table(manager, Head);
    const auto &model = Model(actor);
    if (!Holds(heads, model.head)) return; // Mii のマスクなど
    unsigned need = 0;
    for (unsigned i = 0; i < 2; ++i) need += sides[i].used = Holds(faces, Own(i));
    if (!need || faces->used_count + need > faces->slot_count) return;
    look = &save->look;
    boy = IsBoy(*save);
    head = reinterpret_cast<std::uintptr_t>(heads) + SlotsInTable + HeadSlotBytes * unsigned(model.head.index);
    pointed = false;
    for (unsigned i = 0; i < 2; ++i) {
        auto &side = sides[i];
        side.old = Own(i);
        side.old_slot = InHead<std::uint32_t>(HeadFace[i]);
        side.fresh = {nullptr, -1};
        if (side.used) CALL(BankTable_Acquire)(faces, &side.fresh);
    }
    Enter(Stage::Load);
}
void StepLoad() {
    bool done = true;
    for (unsigned i = 0; i < 2; ++i)
        if (sides[i].used)
            done = CALL(PlayerFaceSlot_RequestLoad)(FaceSlot(Faces(), unsigned(sides[i].fresh.index)), look, boy, int(i)) && done;
    if (!done) return;
    for (unsigned i = 0; i < 2; ++i)
        if (sides[i].used)
            InHead<std::uint32_t>(HeadFace[i]) = std::uint32_t(reinterpret_cast<std::uintptr_t>(FaceSlot(Faces(), unsigned(sides[i].fresh.index))));
    pointed = true;
    buffer = InHead<std::uint8_t>(HeadBuffer);
    InHead<std::uint8_t>(HeadKeys + HeadKeyBytes * (buffer & 1u)) = BrokenKey;
    CALL(vc_UPDATE)(actor);
    Enter(Stage::Swap);
}
void StepSwap() {
    const bool loading = InHead<std::uint8_t>(HeadLoading) != 0;
    if (InHead<std::uint8_t>(HeadBuffer) == buffer || loading) {
        if (!loading && frames > TimeLimit) return Enter(Stage::Abort);
        if (frames % KickFrames == 0) CALL(vc_UPDATE)(actor); // 本人の部品は毎フレーム更新されるとは限らない。頼み直す
        return;
    }
    for (unsigned i = 0; i < 2; ++i) if (sides[i].used) Own(i) = sides[i].fresh;
    Enter(Stage::Release);
}
void StepAbort() {
    if (pointed) {
        if (InHead<std::uint8_t>(HeadLoading)) return; // 新しい枠から読んでいる。終わってから戻す
        for (unsigned i = 0; i < 2; ++i) if (sides[i].used) InHead<std::uint32_t>(HeadFace[i]) = sides[i].old_slot;
        pointed = false;
    }
    if (ReleaseAll(&Side::fresh)) stage = Stage::Idle;
}
#undef CALL
} // namespace

void Reload() { wanted = true; }
bool Busy() { return wanted || stage != Stage::Idle; }
void Step() {
    if (stage == Stage::Idle) {
        if (wanted) Begin();
        wanted = false;
        return;
    }
    if (Manager() != manager) { // 管理役ごと無くなった。枠も一緒に消えている
        stage = Stage::Idle;
        return;
    }
    ++frames;
    if (stage == Stage::Load || stage == Stage::Swap) {
        if (!SameOwner() || (stage == Stage::Load && frames > TimeLimit)) return Enter(Stage::Abort);
        return stage == Stage::Load ? StepLoad() : StepSwap();
    }
    if (stage == Stage::Abort) return StepAbort();
    if (frames > QuietFrames && ReleaseAll(&Side::old)) stage = Stage::Idle; // 描き終わってから返す
}
} // namespace gohan::game::player_face
