#include "game/no_player_push.hpp"
#include "game/hook_batch.hpp"

namespace gohan::game::no_player_push {
namespace {
// 本人の状態更新だけが呼ぶ接触補正の処理。
// 元の状態確認と押し出しフラグのクリアは通し、補正による座標加算とフラグの再設定を飛ばす。
// 普通の歩行、地形との当たり判定、遠隔のプレイヤーの更新は別の経路にある。
constexpr PatchWord words[] = {{0x00650DE4, 0xEA000014u, 0x36873058u}};
constexpr CodeCheck checks[] = {
    {0x00650D6C, 0xD8, 0x20A0E52Au}, // 補正の条件から元の関数の末尾まで
    {0x00653044, 0x28, 0x2E2D2DF2u}, // 本人の判定、呼び出しと戻り後の処理
};
PatchSet patch(NativePatchMemory(), words);
} // namespace

Result Wire() {
    return VerifyNative(checks) ? patch.Wire() : Result::Unsupported;
}
Result Set(bool on) {
    return patch.Set(on);
}
bool IsApplied() { return patch.IsApplied(); }
void Shutdown() { patch.Shutdown(); }
} // namespace gohan::game::no_player_push
