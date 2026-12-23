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
constexpr std::uint8_t BrokenKey = 0xFE;
constexpr unsigned KickFrames = 30, TimeLimit = 150, QuietFrames = 4, RoomFrames = 60; // 最後は、枠の空きを待つ上限
enum class Stage { Idle, Load, Swap, Release, Abort };
Stage stage = Stage::Idle;
bool wanted = false;
unsigned frames = 0;
std::uintptr_t manager = 0;
PlayerHeadSlot *head = nullptr;
void *actor = nullptr;
const PlayerLookRecord *look = nullptr;
bool boy = false, pointed = false; // pointed = 頭が新しい枠を指している
unsigned buffer = 0;
struct Side { // 顔は 2 枚（a・b）
    bool used = false;
    alignas(8) BankHandle fresh{}, old{};
    PlayerFaceSlot *old_slot = nullptr; // 頭が元から指していた顔
} sides[2];
// 枠を借りる関数は、表と番号の 8 バイトを 1 命令でまとめて書く。4 の倍数でない番地だと、その場で落ちる。
static_assert(offsetof(Side, fresh) % 8 == 0 && offsetof(Side, old) % 8 == 0 && alignof(Side) >= 8);

PlayerFaceSlot *&HeadFace(unsigned i) { return i ? head->face_slot_b : head->face_slot_a; }
BankTable *Faces() { return Table(manager, &PlayerPartBanks::face); }
BankHandle &Own(unsigned i) {
    auto &model = Model(actor);
    return i ? model.face_b : model.face_a;
}
// 本人の頭と顔が、始めた時のままか（違えば、片付けが始まったか部屋が変わった）。
bool SameOwner() {
    if (Manager() != manager || player::LocalActor() != actor || Model(actor).head.table != Table(manager, &PlayerPartBanks::head)) return false;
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
// 枠の空きが無く、待てば始められるかもしれない時だけ false。
bool Begin() {
    manager = Manager();
    actor = player::LocalActor();
    const auto *save = OwnSave();
    if (!memory::IsHeapPointer(manager) || !actor || !save) return true;
    auto *faces = Faces(), *heads = Table(manager, &PlayerPartBanks::head);
    const auto &model = Model(actor);
    if (!Holds(heads, model.head)) return true; // Mii のマスクなど
    unsigned need = 0;
    for (unsigned i = 0; i < 2; ++i) need += sides[i].used = Holds(faces, Own(i));
    if (!need) return true;
    if (faces->used_count + need > faces->slot_count) return false;
    look = &save->look;
    boy = IsBoy(*save);
    head = HeadSlot(heads, model.head.index);
    pointed = false;
    for (unsigned i = 0; i < 2; ++i) {
        auto &side = sides[i];
        side.old = Own(i);
        side.old_slot = HeadFace(i);
        side.fresh = {nullptr, -1};
        if (side.used) CALL(BankTable_Acquire)(faces, &side.fresh);
    }
    Enter(Stage::Load);
    return true;
}
void StepLoad() {
    bool done = true;
    for (unsigned i = 0; i < 2; ++i)
        if (sides[i].used)
            done = CALL(PlayerFaceSlot_RequestLoad)(FaceSlot(Faces(), sides[i].fresh.index), look, boy, int(i)) && done;
    if (!done) return;
    for (unsigned i = 0; i < 2; ++i)
        if (sides[i].used)
            HeadFace(i) = FaceSlot(Faces(), sides[i].fresh.index);
    pointed = true;
    buffer = head->swap_count;
    head->loaded_keys[buffer & 1u][0] = BrokenKey;
    CALL(vc_UPDATE)(actor);
    Enter(Stage::Swap);
}
void StepSwap() {
    const bool loading = head->loading != 0;
    if (head->swap_count == buffer || loading) {
        if (!loading && frames > TimeLimit) return Enter(Stage::Abort);
        if (frames % KickFrames == 0) CALL(vc_UPDATE)(actor); // 本人の部品は毎フレーム更新されるとは限らない。頼み直す
        return;
    }
    for (unsigned i = 0; i < 2; ++i) if (sides[i].used) Own(i) = sides[i].fresh;
    Enter(Stage::Release);
}
void StepAbort() {
    if (pointed) {
        if (head->loading) return; // 新しい枠から読んでいる。終わってから戻す
        for (unsigned i = 0; i < 2; ++i) if (sides[i].used) HeadFace(i) = sides[i].old_slot;
        pointed = false;
    }
    if (ReleaseAll(&Side::fresh)) stage = Stage::Idle;
}
#undef CALL
} // namespace

void Reload() {
    wanted = true;
    if (stage == Stage::Idle) frames = 0;
}
bool Busy() { return wanted || stage != Stage::Idle; }
void Step() {
    if (stage == Stage::Idle) {
        if (wanted && (Begin() || ++frames > RoomFrames)) wanted = false; // 画面の複製が、借りた枠を返し終えるのを待つ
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
