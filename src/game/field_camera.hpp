#pragma once
#include <cstdint>

// 村のカメラを外から動かす（公共事業エディター・マップエディター共用。持ち主は 1 つ）。
// 使う間だけ、カメラがプレイヤーを追う毎フレームの処理の 2 語目を「すぐ戻る」にして追従を止め、
// カメラの基準位置を毎フレーム目標へ寄せる。高さのずれ（カメラとプレイヤー）だけ引き継ぐ。
// 全部ゲームのスレッドから呼ぶ。
namespace gohan::game::field_camera {
using Target = void (*)(float (&out)[3]);
enum class Lost : std::uint8_t { None, LeftVillage, NoCamera, Foreign };
bool Wire();     // 起動時（元の語の照合）
void Shutdown(); // 終了時（止めていれば戻す）
// 持ち主が借りる。別の持ち主が借りていれば false。snap なら最初から目標へ置く（滑らせない）。
bool Acquire(const void *owner, Target target, bool snap);
void Release(const void *owner);
bool Available();      // 村の屋外で、カメラとプレイヤーが取れる
bool Following();      // 追従を止めてカメラを動かしている
Lost LostReason();     // 場面が変わった等で手放した理由（Acquire で消える）
void Step();           // 毎フレーム
} // namespace gohan::game::field_camera
