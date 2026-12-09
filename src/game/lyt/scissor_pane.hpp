#pragma once
#include "game/generated/api.hpp"
#include "game/lyt/drawing.hpp"
#include "game/lyt/streaming_picture.hpp"

// 記録列の途中でシザー（GPU の切り抜きの矩形）を切り替える自作の Pane。
// ゲームの Layout はノードごとに 1 枚のシザーしか持てない（再生の前に出す）。窓ごとの中身を
// 画素単位で切るため、Pane の描画の代わりにシザーの命令を記録列へ直接書く（帯の StreamingPicture と同じ形）。
namespace gohan::game::lyt::detail {
// GPU レジスタ 0x065〜0x067（シザーの方式・位置・大きさ）を 1 つのヘッダーで続けて書く。
// 書き方は ゲームの再生（ノードのシザー）と同じ: 0x802F0065 = 連続・3 語・全バイト。
inline constexpr unsigned ScissorHeader = 0x802F0065;
inline constexpr unsigned ScissorInside = 3, ScissorDisabled = 0;
inline constexpr int ScreenPixelsHigh = 240;

// 画面の矩形 [x0, x1) × [y0, y1) を、画面の画像の向き（回した座標）のレジスタの値にする。
// 下の 16 ビットは画面の縦の反転（240 - y）、上の 16 ビットは画面の横の反転（幅 - x）。
// 大きさの語は終わりの画素（含む）。enable が false なら方式 0（切らない）。
struct ScissorWords {
    unsigned mode, position, end;
};
inline ScissorWords MakeScissor(bool enable, int screen_width, const Rect &r) {
    if (!enable || r.width <= 0 || r.height <= 0)
        return {ScissorDisabled, 0, unsigned(screen_width - 1) << 16 | unsigned(ScreenPixelsHigh - 1)};
    const int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    const int x1 = r.x + r.width > screen_width ? screen_width : r.x + r.width;
    const int y1 = r.y + r.height > ScreenPixelsHigh ? ScreenPixelsHigh : r.y + r.height;
    if (x1 <= x0 || y1 <= y0) // 全部が外: 1 画素も通さない所へ置く
        return {ScissorInside, 0, 0};
    return {ScissorInside, unsigned(screen_width - x1) << 16 | unsigned(ScreenPixelsHigh - y1),
            unsigned(screen_width - x0 - 1) << 16 | unsigned(ScreenPixelsHigh - y0 - 1)};
}

#ifdef __3DS__
// Picture の uv_output[0] に (方式, 位置, 終わり) の語を、pane.width に画面の幅を入れて使う。
// 溜まった板を先に流してから書く（それより前の板は前のシザーで描かれる）。
inline unsigned *ScissorPicture(generated::NwLytPane *pane, unsigned *cursor,
                                generated::NwLytDrawInfo *, generated::NwLytDrawContext *context) {
    const bool pending = reinterpret_cast<const unsigned char *>(context)[PendingQuadCountOffset] != 0;
    if (pending)
        cursor = reinterpret_cast<FlushBatch>(generated::DrawCtx_FlushBatch_addr)(context, cursor);
    const auto *words = reinterpret_cast<const unsigned *>(
        reinterpret_cast<const generated::NwLytPicture *>(pane)->uv_output[0]);
    *cursor++ = words[0];
    *cursor++ = ScissorHeader;
    *cursor++ = words[1];
    *cursor++ = words[2];
    return cursor;
}
#endif
} // namespace gohan::game::lyt::detail
