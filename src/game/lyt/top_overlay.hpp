#pragma once
#include "core/feature.hpp"
#include "game/generated/api.hpp"

// 上画面の gohan の絵だけを載せる一覧。ゲームは上画面を「世界の 3D → 2D → メニューの 3D」の順に描くので、
// 2D の一覧に載せると、カタログや持ち物の 3D の下になる。この一覧は、メニューの 3D の後に描く。
// 普段の画面ではメニューの 3D が何も描かないので、2D の一覧の最後に載せるのと同じになる。
namespace gohan::game::lyt {
// 描く所を横取りできた時だけ。できなければ nullptr で、今までどおり 2D の一覧に載せる。
generated::SsysMaLayoutList *TopOverlay();
const core::Feature &TopOverlayFeature(); // 描画の接続より先に登録する（後から外れる）

namespace detail {
constexpr int LeftEye = 0x400, RightEye = 0x410;
struct OverlayCalls {
    void (*record)(generated::SsysMaLayoutList *);
    void (*viewport)(generated::SsysMaLayoutMgr *, int width, int height);
    void (*replay)(generated::SsysMaLayoutList *, int display);
};
// ゲームが 2D の一覧を描く時と同じ順。左目で記録して描き、右目は描くだけで、済んだら一覧から外す。
inline void DrawOverlay(generated::SsysMaLayoutList &list, generated::SsysMaLayoutMgr *manager, int display, const OverlayCalls &calls) {
    if (!list.head || !manager || (display != LeftEye && display != RightEye)) return;
    if (display == LeftEye) calls.record(&list);
    calls.viewport(manager, 400, 240);
    calls.replay(&list, display);
    if (display != RightEye) return;
    for (auto *node = list.head; node;) {
        auto *next = node->next;
        node->prev = node->next = nullptr;
        node = next;
    }
    list.head = list.tail = nullptr;
}
} // namespace detail
} // namespace gohan::game::lyt
