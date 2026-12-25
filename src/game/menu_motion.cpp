#include "game/menu_motion.hpp"
#ifdef GOHAN_DEV
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/menu_load_rules.hpp"
#include <3ds.h>

namespace gohan::game::menu_motion {
namespace {
// ゲームの 2D のアニメは、1 か所の関数が時刻を進める。くり返さない物は「時刻と、最後のコマの小さい方」を入れるので、
// いつも最後のコマを入れさせる。終わりの判定・最後の絵・後片付けは、元の順番のまま走る。
const PatchWord words[] = {
    {0x005689C4, 0xEEB00A60, 0x32511EDA}, // 順再生: vmovcc.f32 s0, s1 → vmov.f32 s0, s1
    {0x00568984, 0xE1A00000, 0xEEE5658E}, // 逆再生: 途中の枝を通さず、最初のコマへ
};
PatchSet patches(NativePatchMemory(), words);

// ---- 画面の読み込みの待ち ----
// 作りかけの物は、管理役が 1 フレームに 1 回ずつ作成の関数を呼んで進める。メニューの画面は、ファイルの読み込みと組み立てを
// 何段にも分けているので、段の数だけフレームを待つ。ファイルは別のスレッドが読むので、少し休みながら続けて呼べば、すぐ終わる。
using Address = std::uintptr_t;
constexpr Address CreateStep = 0x0051FF8C;     // 作成の関数の組（準備・本体・後始末）を順に呼ぶ
constexpr Address InvokeCreate = 0x00520010;   // (物) → 作成を 1 回進めた結果
constexpr Address MenuPrepare = 0x006A9F30;    // メニューの画面だけが持つ準備の関数。何度呼んでも、一覧には 1 度しか足さない
constexpr unsigned PrepareSlot = 8;            // 仮想表の中の準備の関数
menu_load::WaitBudget budget;

std::uint32_t Milliseconds() { return std::uint32_t(svcGetSystemTick() * 1000 / SYSCLOCK_ARM11); }
bool IsMenuScreen(Address object) {
    const auto word = [](Address at) { return *reinterpret_cast<const std::uint32_t *>(at); };
    const Address table = word(object);
    return memory::Readable(table + PrepareSlot, 4) && word(table + PrepareSlot) == MenuPrepare;
}
extern "C" int GohanCreateScreen(Address object) {
    const auto create = [object] { return reinterpret_cast<int (*)(Address)>(InvokeCreate)(object); };
    if (!IsMenuScreen(object)) return create();
    return menu_load::Hurry(budget, create, Milliseconds, [] { svcSleepThread(1000000); });
}
// 空き 2 語と呼び出し 1 語を、「戻り先を入れて、次の語の番地へ飛ぶ」に替える。R0 は物。
const PatchWord load_words[] = {
    {0x0051F66C, std::uint32_t(reinterpret_cast<Address>(GohanCreateScreen)), 0xB3E9FF38},
    {0x0051F664, 0xE28FE004, 0x38073BAC}, // add lr, pc, #4
    {0x0051F668, 0xE51FF004, 0x38073BAC}, // ldr pc, [pc, #-4]
};
PatchSet load(NativePatchMemory(), load_words);
constexpr CodeCheck LoadCheck[] = {{0x0051F650, 20, 0x462AE6AB}, {0x0051F670, 24, 0x917E524C}, {CreateStep, 132, 0xC63C5E51}, {MenuPrepare, 40, 0x00633C61}};
bool load_ready = false;
} // namespace
void Wire() {
    patches.Wire();
    load_ready = VerifyNative(LoadCheck) && load.Wire() == Result::Ok;
}
Result Set(bool on) {
    const auto result = patches.Set(on);
    if (load_ready && (result == Result::Ok || !on)) load.Set(on);
    return result;
}
bool IsActive() { return patches.IsApplied(); }
void Shutdown() {
    load.Shutdown();
    load_ready = false;
    patches.Shutdown();
}
} // namespace gohan::game::menu_motion
#endif
