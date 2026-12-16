#include "game/room_trash.hpp"
#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/hhd_trash.hpp"
#include "game/hook_batch.hpp"
#include "game/indoor_module.hpp"
#include "game/memory.hpp"
#include "game/room_trash_rules.hpp"
#include <cstddef>

// 模様替えの選択・掴む・動かすはゲームのまま。チップ（下画面の家具の絵）は、離した時に最後の指の点を見て置き場所を決める。
// ゴミ箱の上にいる間、その点を押し始めの点に書き替えておくと、離した時にゲーム自身が元の位置へ戻し、掴みの状態も片付ける。
// その後で家具を消す。消した家具のチップはゲームが片付けないので、退場の状態へ替える。
namespace gohan::game::room_trash {
namespace {
using namespace generated;
namespace module = indoor_module;
using Furniture = AcnlFurnitureLifecyclePrefix_F016;
using Guide = BsMenuRoomLightSwitch_T022;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(offsetof(Furniture, behavior_flags) == 1892);
static_assert(offsetof(Guide, angleGuidePane) == 0x474);
// 画面の本体の中のチップの並びと、チップの中の位置。
constexpr unsigned Chips = 1176, ChipBytes = 1120;
constexpr unsigned ChipCalc = 12, ChipCalcAdjust = 16, ChipRecord = 1032, ChipFollowCount = 1036, ChipFollowers = 1044;
constexpr unsigned ChipStart = 1068, ChipNow = 1084, ChipInUse = 1117; // 点は x・y の float 2 つ
// 家具の管理役の中: 1 つで掴んだ記録、まとめて掴んだ記録の並びと数。
constexpr unsigned ManagerSingle = 20, ManagerGroup = 1996, ManagerGroupStride = 20, ManagerGroupCount = 4246;
constexpr unsigned RecordActor = 4;               // 記録の中: 家具の実体の番号
constexpr unsigned ReadySlot = 144 / 4;           // 家具の仮想表: 今すぐ状態を替えられるか
constexpr std::uint16_t RemoveLater = 0x800;      // 替えられない時に立てる旗（ゲーム自身の片付けと同じ）
constexpr int StateRemove = 6;
constexpr std::uint8_t Priority = 6;              // 置いてあるチップと同じ（後に足すので手前）。掴んでいるチップ（7）の奥
constexpr std::uint32_t SoundOver = 0x0100080B, SoundThrow = 0x01000962;
constexpr unsigned RetryFrames = 30, RetireFrames = 3;

enum class Stage { Idle, Shown, Leaving, Retiring };
enum class State { Wait, Over, Off, Thrown };
bool wired = false, enabled = false, build_failed = false;
HhdTrash trash;
Stage stage = Stage::Idle;
State state = State::Wait;
unsigned wait_frames = 0;
std::uintptr_t target_chip = 0; // ゴミ箱の上に来ているチップ
rules::HeldList held;

template <class T> T &At(std::uintptr_t base, unsigned offset) { return *reinterpret_cast<T *>(base + offset); }
std::uintptr_t ChipAt(std::uintptr_t editor, int index) { return editor + Chips + ChipBytes * unsigned(index); }
bool InUse(std::uintptr_t chip) { return At<const std::uint8_t>(chip, ChipInUse) != 0; }

// 左下の十字キーの案内はゴミ箱と重なるので、出している間は隠す。
Guide *guide_owner = nullptr;
NwLytPane *guide_pane = nullptr;
bool guide_visible = false;
void HideGuide(bool hide) {
    auto *owner = *reinterpret_cast<g_BsMenuRoomLightSwitch_t *>(g_BsMenuRoomLightSwitch_addr);
    NwLytPane *pane = nullptr;
    if (memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(owner)) &&
        reinterpret_cast<std::uintptr_t>(owner->vtable) == BsMenuRoomLightSwitch_vtable)
        pane = static_cast<NwLytPane *>(owner->angleGuidePane);
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(pane))) pane = nullptr;
    if (owner != guide_owner || pane != guide_pane) { // 画面ごと無くなった古い物には戻さない
        guide_owner = nullptr;
        guide_pane = nullptr;
    }
    if (hide && pane) {
        if (!guide_pane) {
            guide_owner = owner;
            guide_pane = pane;
            guide_visible = (pane->flags & 1u) != 0;
        }
        lyt::SetVisible(pane, false);
    } else if (guide_pane) {
        lyt::SetVisible(guide_pane, guide_visible);
        guide_owner = nullptr;
        guide_pane = nullptr;
    }
}

struct Place { // 1 フレームの間だけ使う、モジュールと画面の番地
    std::uintptr_t code = 0, furniture = 0, editor = 0;
};
Place Find() {
    Place place{module::Base(), module::FurnitureBase(), module::Editor()};
    if (!place.code || !place.furniture || !module::EditorOpen() || module::Frozen()) return {}; // 止めた画面では、退場して待つ
    return place;
}
std::uintptr_t Record(const Place &place, std::int16_t index) {
    return reinterpret_cast<std::uintptr_t (*)(const std::int16_t *)>(place.furniture + module::furniture_code::RecordGet)(&index);
}
// 記録が生きていて、3D の実体もあるならその家具。
Furniture *Actor(const Place &place, std::int16_t index) {
    if (!reinterpret_cast<int (*)(const std::int16_t *)>(place.furniture + module::furniture_code::RecordIsAlive)(&index)) return nullptr;
    int actor = At<const int>(Record(place, index), RecordActor); // 見つからないと書き替えられるので写しを渡す
    return CALL(FtrActorRef_GetOrInvalidate)(&actor);
}
std::uintptr_t DraggedChip(const Place &place) {
    for (int i = 0; i < rules::RecordCount; ++i) {
        const auto chip = ChipAt(place.editor, i);
        if (InUse(chip) && At<const std::uint32_t>(chip, ChipCalc) == place.code + module::editor_code::ChipDrag &&
            !At<const std::uint32_t>(chip, ChipCalcAdjust))
            return chip;
    }
    return 0;
}
void AddChip(std::uintptr_t chip) {
    held.Add(At<const std::int16_t>(chip, ChipRecord));
    const auto count = At<const std::uint32_t>(chip, ChipFollowCount);
    const std::uintptr_t followers = At<const std::uint32_t>(chip, ChipFollowers);
    if (!memory::IsHeapPointer(followers)) return;
    for (unsigned i = 0; i < count && i < unsigned(rules::RecordCount); ++i) {
        const std::uintptr_t other = At<const std::uint32_t>(followers, 4 * i);
        if (memory::IsHeapPointer(other)) held.Add(At<const std::int16_t>(other, ChipRecord));
    }
}
// 掴んでいる家具を全部控える: 掴んだチップ、一緒に動くチップ（上に載った物）、範囲選択でまとめて掴んだ物。
void Capture(const Place &place) {
    held.Clear();
    AddChip(target_chip);
    const auto table = std::uint32_t(Record(place, 0));
    const std::uintptr_t slot = At<const std::uint32_t>(place.code, module::editor_code::FurnitureManagerLiteral);
    const std::uintptr_t manager = memory::Readable(slot, 4) ? At<const std::uint32_t>(slot, 0) : 0;
    if (memory::IsHeapPointer(manager)) {
        held.Add(rules::RecordIndex(table, At<const std::uint32_t>(manager, ManagerSingle)));
        const unsigned count = At<const std::uint8_t>(manager, ManagerGroupCount);
        for (unsigned i = 0; i < count && i < unsigned(rules::RecordCount); ++i)
            held.Add(rules::RecordIndex(table, At<const std::uint32_t>(manager, ManagerGroup + ManagerGroupStride * i)));
    }
    // チップを結ぶ。載っている物が途中で増えると、通り過ぎたチップの物かもしれないので、結ぶ物が無くなるまで見直す。
    for (bool linked = true; linked;) {
        linked = false;
        for (int i = 0; i < rules::RecordCount; ++i) {
            const auto chip = ChipAt(place.editor, i);
            if (!InUse(chip)) continue;
            auto *entry = held.Find(At<const std::int16_t>(chip, ChipRecord));
            if (!entry || entry->chip) continue;
            entry->chip = chip;
            AddChip(chip);
            linked = true;
        }
    }
    held.Filter([&](rules::Held &entry) {
        entry.actor = reinterpret_cast<std::uintptr_t>(Actor(place, entry.record));
        return entry.actor != 0;
    });
}
// 1 つでも消したら true。
bool RemoveHeld(const Place &place) {
    bool removed = false;
    for (const auto &entry : held.Items()) {
        auto *actor = Actor(place, entry.record);
        if (!actor || reinterpret_cast<std::uintptr_t>(actor) != entry.actor) continue; // 控えた後に別の家具へ替わった
        const auto *vt = static_cast<const std::uintptr_t *>(actor->vtable);
        if (!reinterpret_cast<int (*)(Furniture *)>(vt[ReadySlot])(actor))
            actor->behavior_flags |= RemoveLater;
        else if (!CALL(AcFtr_ChangeState)(actor, static_cast<AcnlFurnitureState_F016>(StateRemove)))
            continue; // 断られた。家具が残るのでチップも残す
        removed = true;
        if (entry.chip && InUse(entry.chip))
            reinterpret_cast<void (*)(std::uintptr_t, std::uintptr_t, int)>(place.code + module::editor_code::ChangeState)(
                entry.chip, place.code + module::editor_code::ChipOut, 0);
    }
    held.Clear();
    return removed;
}
void LetGo() { // ゴミ箱を使わずに終わる
    sound::Suspend(false);
    target_chip = 0;
    held.Clear();
}

void StepState(const Place &place, const Input &in) {
    const bool over = !in.menu_visible && in.touching && rules::Over(in.x, in.y);
    if (state == State::Over) {
        const auto calc = At<const std::uint32_t>(target_chip, ChipCalc);
        if (calc == place.code + module::editor_code::ChipDrag && (!in.touching || over || in.menu_visible)) {
            // 触れている間はゲームが毎フレーム今の点を書くので、離したフレームだけこれが使われる。
            At<std::uint32_t>(target_chip, ChipNow) = At<const std::uint32_t>(target_chip, ChipStart);
            At<std::uint32_t>(target_chip, ChipNow + 4) = At<const std::uint32_t>(target_chip, ChipStart + 4);
            if (!in.menu_visible) { // メニューが開いた時は、点だけ戻して放す
                if (in.touching) Capture(place);
                return;
            }
        }
        // 元の位置へ戻し終えた。戻す音は鳴らさない。メニューが開いてタッチを止めた時もゲームは離したと見なすが、
        // 指がまだ触れていれば捨てる操作ではない。
        if (calc == place.code + module::editor_code::ChipDrop && !in.menu_visible && !in.finger_down && RemoveHeld(place)) {
            sound::Suspend(false);
            target_chip = 0;
            trash.Play(HhdTrash::Motion::Ok);
            sound::Play(SoundThrow);
            state = State::Thrown;
            return;
        }
        // 外れた。離す以外で掴みが終わった。または、消せる物が無かった。
        LetGo();
        trash.Play(HhdTrash::Motion::Off);
        state = State::Off;
        return;
    }
    if (state == State::Thrown) {
        if (trash.Done()) state = State::Wait;
        return;
    }
    if (state == State::Off && trash.Done()) state = State::Wait;
    if (!over) return;
    target_chip = DraggedChip(place);
    if (!target_chip) return;
    trash.Play(HhdTrash::Motion::On);
    sound::Play(SoundOver); // 鳴らしてから止める。止めるのは新しく鳴らす分だけ
    Capture(place);
    sound::Suspend(true);
    state = State::Over;
}
const CodeCheck checks[] = {
    {RoomTrashCall0_addr, RoomTrashCall0_len, RoomTrashCall0_crc32},
    {RoomTrashCall1_addr, RoomTrashCall1_len, RoomTrashCall1_crc32},
};
} // namespace

Result Wire() {
    if (!wired && !VerifyNative(checks)) return Result::Unsupported;
    wired = true;
    return Result::Ok;
}
void Enable(bool on) {
    enabled = on && wired;
    build_failed = false;
}
bool Step(const Input &in) {
    if (!wired) return false;
    const Place place = Find();
    const bool want = enabled && place.editor;
    bool report = false;
    if (stage == Stage::Idle) {
        if (!want) wait_frames = 0;
        else if (wait_frames) --wait_frames;
        else if (const auto &file = SharedTrashFile().Data(); HhdTrash::HasRoom(file) && trash.Build(file, Priority)) {
            build_failed = false;
            state = State::Wait;
            stage = Stage::Shown;
        } else { // 開き始めの時だけヒープが足りないことがある。項目は ON のまま、少し後に組み直す
            trash.Reset();
            report = !build_failed;
            build_failed = true;
            wait_frames = RetryFrames;
        }
    }
    HideGuide(want && stage == Stage::Shown);
    if (stage == Stage::Idle) return report;
    if (stage == Stage::Retiring) {
        if (++wait_frames >= RetireFrames) {
            trash.Reset();
            stage = Stage::Idle;
            wait_frames = 0;
        }
        return false;
    }
    if (stage == Stage::Shown && !want) {
        LetGo();
        trash.Play(HhdTrash::Motion::Out);
        stage = Stage::Leaving;
    }
    const bool moving = trash.Step();
    if (stage == Stage::Leaving && !moving) { // ここから描かない。返すのは数フレーム後
        stage = Stage::Retiring;
        wait_frames = 0;
        return false;
    }
    if (stage == Stage::Shown) StepState(place, in);
    trash.Draw();
    return false;
}
void Shutdown() {
    enabled = wired = false;
    LetGo();
    HideGuide(false);
    trash.Detach();
}
#undef CALL
} // namespace gohan::game::room_trash
