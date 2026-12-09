#pragma once
#include "menu/types.hpp"
#include <cstdint>

// デスクトップ型メニューの窓の状態（docs/design/desktop.md 第 3.1・3.2 節）。
// ゲームや描画の API を使わない純粋な状態。座標は上画面（400×240）の画素。
namespace gohan::menu::desktop {
struct Rect {
    int x = 0, y = 0, width = 0, height = 0;
    bool Contains(int px, int py) const { return px >= x && py >= y && px < x + width && py < y + height; }
};
inline bool operator==(const Rect &a, const Rect &b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

// 設計値（第 1.3 節）。
inline constexpr Rect kWorkArea{4, 4, 392, 210};   // 窓を開く時に置く範囲（下はタスクバー）
// 最小は題・住所・1 行・状態行が入る大きさ（2026-12-09 利用者の指示で 180×100 から小さくした）。
inline constexpr int kMinWidth = 100, kMinHeight = 64;
inline constexpr int kMaxWidth = 400, kMaxHeight = 240;
inline constexpr int kTitleHeight = 15;            // 題の行（つかむと移動）
// 端の当たり: 窓の内側 kEdgeWidth と外側 kEdgeOutside。角は辺より広い（利用者の指示で広げた）。
inline constexpr int kEdgeWidth = 4, kEdgeOutside = 3, kCornerSize = 10;
// 画面の外へ出してよいが、つかみ直せるよう横は kKeepVisible 画素、縦は題の行が画面に残る所まで。
inline constexpr int kKeepVisible = 40, kTaskbarTop = 218;
inline constexpr int kCloseSize = 11;              // 題の右端の ×（端の判定より内側）
inline constexpr int kNextOffset = 12;             // 別ウィンドウはずらして開く
inline constexpr Rect kRootRect{52, 22, 250, 132}; // 初回の root（見本 d1）
inline constexpr Rect kFolderRect{52, 14, 250, 196};
inline constexpr unsigned kWindowCapacity = 4;     // 器の大きさ。実際の上限は SetLimit（段 1 の実測で決める）
inline constexpr unsigned kDefaultLimit = 2;
inline constexpr unsigned kHistoryDepth = 8;

enum Edge : std::uint8_t { EdgeNone = 0, EdgeLeft = 1, EdgeRight = 2, EdgeTop = 4, EdgeBottom = 8 };

struct Place {
    u16 folder = kNoItem;
    u16 scroll = 0; // 中身の先頭からの画素（十字で連続して動く）
};
struct Window {
    u16 id = 0;        // 0 は空き
    Place place{};
    Rect rect{};
    Place history[kHistoryDepth]{};
    std::uint8_t depth = 0; // 戻れる数
    Place forward[kHistoryDepth]{};
    std::uint8_t forward_depth = 0; // 進める数（戻った後だけ。新しく進むと消える）
};

enum class Part : std::uint8_t { Background, Title, Close, Edge, Content };
struct Hit {
    u16 id = 0;
    Part part = Part::Background;
    std::uint8_t edges = EdgeNone;
};

// 閉じる時に残す写し（起動中だけ。再起動はまたがない）。
struct Snapshot {
    Window windows[kWindowCapacity]{}; // 背面→前面
    unsigned count = 0;
    u16 next_id = 1;
};

class Desktop {
  public:
    void SetLimit(unsigned limit); // 1..kWindowCapacity
    unsigned Limit() const { return limit_; }
    unsigned Count() const { return count_; }
    // order は背面 0 → 前面 Count()-1。
    const Window &At(unsigned order) const { return windows_[order]; }
    const Window *Find(u16 id) const;
    u16 FrontId() const { return count_ ? windows_[count_ - 1].id : 0; }

    // 新しい窓を前面に開く。上限なら 0。rect は作業領域に補正し、前面の窓と同じ位置ならずらす。
    u16 Open(u16 folder, Rect rect);
    bool Close(u16 id);
    bool Front(u16 id);
    // 窓の中で別のフォルダへ進む（今の場所を履歴に積む）・戻る。
    bool Navigate(u16 id, u16 folder);
    bool Back(u16 id);
    bool Forward(u16 id); // 戻る前の場所へ進む
    bool SetScroll(u16 id, u16 scroll);
    // 移動: 題の行と × が作業領域から失われないよう補正する。
    bool MoveTo(u16 id, int x, int y);
    // 端での大きさ変更: つかんだ時の矩形 start と、そこからの移動量。反対側の辺は動かさない。
    bool Resize(u16 id, Rect start, std::uint8_t edges, int dx, int dy);

    // 前面から当たりを探す。
    Hit HitTest(int x, int y) const;

    Snapshot Save() const;
    // folder_ok が false の場所は、履歴の中の有効な親か root に戻す。矩形は補正する。
    bool Restore(const Snapshot &snapshot, bool (*folder_ok)(u16), u16 root);

  private:
    Window windows_[kWindowCapacity]{};
    unsigned count_ = 0;
    unsigned limit_ = kDefaultLimit;
    u16 next_id_ = 1;
    int IndexOf(u16 id) const;
};

Rect ClampMove(Rect rect);
Rect ClampSize(Rect rect);
std::uint8_t EdgesAt(const Rect &rect, int x, int y);
} // namespace gohan::menu::desktop
