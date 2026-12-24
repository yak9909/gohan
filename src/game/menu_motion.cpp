#include "game/menu_motion.hpp"
#ifdef GOHAN_DEV

namespace gohan::game::menu_motion {
namespace {
// ゲームの 2D のアニメは、1 か所の関数が時刻を進める。くり返さない物は「時刻と、最後のコマの小さい方」を入れるので、
// いつも最後のコマを入れさせる。終わりの判定・最後の絵・後片付けは、元の順番のまま走る。
const PatchWord words[] = {
    {0x005689C4, 0xEEB00A60, 0x32511EDA}, // 順再生: vmovcc.f32 s0, s1 → vmov.f32 s0, s1
    {0x00568984, 0xE1A00000, 0xEEE5658E}, // 逆再生: 途中の枝を通さず、最初のコマへ
};
PatchSet patches(NativePatchMemory(), words);
} // namespace
void Wire() { patches.Wire(); }
Result Set(bool on) { return patches.Set(on); }
bool IsActive() { return patches.IsApplied(); }
void Shutdown() { patches.Shutdown(); }
} // namespace gohan::game::menu_motion
#endif
