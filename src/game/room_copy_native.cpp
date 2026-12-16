#include "game/room_copy.hpp"
#include "game/furniture_actor.hpp"
#include "game/hook_batch.hpp"
#include "game/indoor_module.hpp"
#include "game/room_catalog.hpp"
#include "game/room_place.hpp"

namespace gohan::game::room_copy {
namespace {
using namespace generated;
namespace module = indoor_module;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
// 模様替えの画面の中: チップ（下画面の家具の絵）の並びと、選んでいるチップ。
constexpr unsigned Chips = 1176, ChipBytes = 1120, ChipCount = 112, EditorSelected = 129100;
// チップの中。点は x・y の float 2 つ（下画面の中心が原点、y は上が正）。
constexpr unsigned ChipCalc = 12, ChipCalcAdjust = 16, ChipRecord = 1032, ChipStart = 1068, ChipNow = 1084;
constexpr unsigned ChipHold = 1092; // 触れてからのフレーム数。6 でゲームが掴む
constexpr unsigned ChipGrouped = 1114, ChipInUse = 1117;
constexpr unsigned RecordActor = 4; // 家具の記録の中: 実体の番号
constexpr std::uint32_t HoldLimit = 5;
constexpr unsigned HoldFrames = 18;
constexpr float MoveLimit = 24.0f;
constexpr std::uint32_t SoundCopy = 0x01000395;

bool wired = false;
ConfirmChoice choice;
bool choosing = false, waiting = false; // 窓が出ている・決めた後、画面の操作が片付くのを待っている
std::uintptr_t held_chip = 0, editor = 0;
unsigned held_frames = 0;
struct Source {
    std::uint16_t id = 0, flags = 0;
    unsigned rotation = 0;
    int x = 0, z = 0;
} source;

template <class T> T &At(std::uintptr_t base, unsigned offset) { return *reinterpret_cast<T *>(base + offset); }
// 触れたまま動かしていないチップ。無ければ 0。
std::uintptr_t HeldChip(const Input &in) {
    if (!room_catalog::Enabled() || !in.touching || in.others || !module::EditorOpen() || module::Frozen() || room_place::Busy() || room_catalog::Busy()) return 0;
    const auto base = module::Editor(), first = base + Chips;
    const std::uintptr_t chip = At<const std::uint32_t>(base, EditorSelected);
    if (chip < first || chip >= first + ChipBytes * ChipCount || (chip - first) % ChipBytes || !At<const std::uint8_t>(chip, ChipInUse) ||
        At<const std::uint8_t>(chip, ChipGrouped) || At<const std::uint32_t>(chip, ChipCalc) != module::Base() + module::editor_code::ChipSelect ||
        At<const std::uint32_t>(chip, ChipCalcAdjust))
        return 0;
    const float dx = At<const float>(chip, ChipNow) - At<const float>(chip, ChipStart);
    const float dy = At<const float>(chip, ChipNow + 4) - At<const float>(chip, ChipStart + 4);
    return dx * dx + dy * dy < MoveLimit * MoveLimit ? chip : 0;
}
// チップの家具の、品・向き・基準のマスを控える。
bool ReadSource(std::uintptr_t chip) {
    const auto furniture = module::FurnitureBase();
    const auto index = At<const std::int16_t>(chip, ChipRecord);
    if (!furniture || index < 0 || index >= std::int16_t(ChipCount)) return false;
    const auto record = reinterpret_cast<std::uintptr_t (*)(const std::int16_t *)>(furniture + module::furniture_code::RecordGet)(&index);
    if (!record || (record & 3) || !memory::Readable(record + RecordActor, 4)) return false;
    int number = At<const int>(record, RecordActor); // 見つからないと書き替えられるので写しを渡す
    auto *actor = CALL(FtrActorRef_GetOrInvalidate)(&number);
    if (!furniture_actor::Ready(actor)) return false;
    int x = -1, z = -1;
    const std::uint16_t no_turn[4]{};
    if (!CALL(AcFtr_FindCurrentAnchor)(actor, &x, &z, nullptr, no_turn)) return false;
    const auto *item = furniture_actor::At(x, z, actor->currentLayer);
    if (!item) return false;
    source = {item->id, std::uint16_t(item->flags & 0x3FFF), unsigned(item->flags >> 14), x, z};
    return true;
}
void StepHold(const Input &in) {
    const auto chip = HeldChip(in);
    if (chip != held_chip) held_frames = 0;
    held_chip = chip;
    if (!chip) return;
    // ゲームが掴み始める手前で数を止めておく。0 へ戻すと、選んだ動きが始めからになって震える。
    if (auto &hold = At<std::uint32_t>(chip, ChipHold); hold > HoldLimit) hold = HoldLimit;
    if (++held_frames < HoldFrames) return;
    held_chip = 0;
    held_frames = 0;
    if (!ReadSource(chip)) return;
    const float x = At<const float>(chip, ChipNow), y = At<const float>(chip, ChipNow + 4);
    const auto code = module::Base();
    editor = module::Editor();
    reinterpret_cast<void (*)(std::uintptr_t)>(code + module::editor_code::ChipCancelSelect)(chip);
    reinterpret_cast<void (*)(std::uintptr_t)>(code + module::editor_code::EndSelect)(editor);
    if (At<const std::uint32_t>(editor, EditorSelected) || !module::Freeze()) return;
    choosing = choice.Open(x, y, u"複製", SoundCopy);
    if (!choosing) module::Unfreeze();
}
const CodeCheck checks[] = {
    {RoomCopyCall0_addr, RoomCopyCall0_len, RoomCopyCall0_crc32},
    {RoomCopyCall1_addr, RoomCopyCall1_len, RoomCopyCall1_crc32},
};
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    if (room_place::Wire() != Result::Ok || !VerifyNative(checks)) return Result::Unsupported;
    wired = true;
    return Result::Ok;
}
bool Step(const Input &in) {
    if (!wired) return true;
    if (choosing) {
        const bool here = module::Frozen() && module::Editor() == editor;
        choice.Step(here && !in.others && room_catalog::Enabled(), in.keys, in.touching, in.x, in.y);
        if (choice.Busy() && !choice.Discarding()) return true;
        waiting = choice.TakeResult() == ConfirmChoice::Result::Yes && here;
        module::Unfreeze();
        choosing = false;
        return true;
    }
    if (choice.Busy()) { // 窓が出る前にやめた。読み込みの終わりを待って片付ける
        choice.Step(false, in.keys, in.touching, in.x, in.y);
        return true;
    }
    if (waiting) {
        if (in.others || !module::EditorOpen() || module::Editor() != editor) waiting = false;
        if (!waiting || !module::EditorIdle()) return true;
        waiting = false;
        return room_place::PlaceCopy(source.id, source.flags, source.rotation, source.x, source.z);
    }
    StepHold(in);
    return true;
}
bool Choosing() { return choosing; }
void Cancel() { waiting = false; }
void Shutdown() {
    if (choosing) module::Unfreeze();
    choice.Shutdown();
    choosing = waiting = wired = false;
    held_chip = 0;
}
#undef CALL
} // namespace gohan::game::room_copy
