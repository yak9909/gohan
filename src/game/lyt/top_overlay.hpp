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
// ゲームが 2D の一覧を描く時と同じ順。左目で記録して描き、右目は描くだけで、済んだら一覧から外す。
// Calls は record(一覧)・viewport(管理者, 幅, 高さ)・replay(一覧, 目) を持つ型。ゲームの番地を関数ポインタの値にして渡すと、
// コンパイラが「関数でない所への呼び出し」とみなして、呼び出しごと消す。型で渡し、番地はその中で直に呼ぶ。
template <class Calls> void DrawOverlay(generated::SsysMaLayoutList &list, generated::SsysMaLayoutMgr *manager, int display) {
    if (!list.head || !manager || (display != LeftEye && display != RightEye)) return;
    if (display == LeftEye) Calls::record(&list);
    Calls::viewport(manager, 400, 240);
    Calls::replay(&list, display);
    if (display != RightEye) return;
    for (auto *node = list.head; node;) {
        auto *next = node->next;
        node->prev = node->next = nullptr;
        node = next;
    }
    list.head = list.tail = nullptr;
}
// 地図は通常の上画面の後、通知や自前の一覧より前に描く。地図単独でも両目に出す。
template <class Calls> void DrawTopLayers(generated::SsysMaLayoutList &list, generated::SsysMaLayoutMgr *manager, int display) {
    if (!manager || (display != LeftEye && display != RightEye)) return;
    Calls::miniMap(display);
    DrawOverlay<Calls>(list, manager, display);
}
} // namespace detail
} // namespace gohan::game::lyt
