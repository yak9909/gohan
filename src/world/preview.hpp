#pragma once
#include "core/feature.hpp"
#include <cstdint>
#include <span>

// 公共事業の設置のプレビュー（建物 1 体を半透明で揺らして描く。持ち主は 1 つ）。
// ファイルの大きさは作業のスレッドで引いて覚える。読み込みは 1 本ずつ、読み込みの途中では片付けない
// （途中でヒープを返すと、ゲームの読み込み係が返したヒープへ書き続ける）。種類を替えたら切れ目で作り直す。
// 大きさを引くには 1 種類で約 0.1 秒かかるので、選びそうな種類は Prefetch で先に引いておく。
namespace gohan::world::Preview {
bool Show(const void *owner, std::uint16_t id, unsigned x, unsigned y);
void Hide(const void *owner);
// 手が空いている間に、並びの種類の大きさを 1 つずつ引いて覚える（Show で頼まれた種類が先。隠している間も進む）。
void Prefetch(std::span<const std::uint16_t> ids);
void StopPrefetch(); // 引き終えた分は覚えておく
struct Status {
    bool unavailable = false; // この建物には出せるプレビューが無い（ファイルが無い・fobj_ / sobj_ でない）
    bool ready = false, failed = false;
    unsigned failure = 0;     // 失敗の理由（SceneResources の Error）
    int id = -1;              // この状態がどの建物の物か（-1 = まだ何も見ていない）
};
Status Get();
void SetWave(std::uint8_t alpha, std::uint8_t wave, std::uint8_t speed);
const core::Feature &Feature();
} // namespace gohan::world::Preview
