#pragma once
#include <cstdint>

// マップエディターの判断（PC でも試す）。ゲームのメモリには触れない。
// 座標: 下画面の画素 (px, py) は左上が原点。今の見え方（倍率・見える所・真ん中のマス）は View が持つ。
namespace gohan::features::map_editor::rules {
inline constexpr int Near = 7;                  // 上画面に印を出す、真ん中のマスの周りの一辺
inline constexpr int TilesX = 112, TilesY = 96; // 村のマス
inline constexpr float WorldTile = 32.0f;       // 村の 1 マスの世界の長さ
inline constexpr float HoldSlop = 24.0f;        // 押した点からこれだけ動いたら長押しをやめる
inline constexpr unsigned PickFrames = 15;      // スポイトの長押し
inline constexpr unsigned PickShowFrames = 6;   // 進み具合のバーを出し始める
inline constexpr unsigned TraceSteps = 256;     // なぞった線 1 回で進むマスの上限（始めのマスは別）
inline constexpr unsigned MaxCursor = 128;      // 上画面のカーソルのマス
inline constexpr int NearMargin = 1;            // その外側、何マスまで上画面に出すか
inline constexpr int MaxRange = 7;              // 実行範囲の一辺の上限
inline constexpr unsigned LiftFrames = 6;       // 範囲の中の長押しで持ち上げる
inline constexpr unsigned MaxCarry = unsigned(TilesX * TilesY); // 持ち上げる・写す物の数
inline constexpr float CarryHysteresis = 2.0f / 32.0f; // 持ち上げた物の行き先の揺れ止め（マス）
inline constexpr std::uint16_t EmptyItem = 0x7FFE, FgobjMax = 0xFD, MyDesignItem = 0x9D;
inline constexpr std::uint32_t NoPlaceItem = 0xFFFF; // 配置するアイテムが未設定（メニューの値）

enum class Mode : std::uint8_t { Place, Erase, Select, Pick, Count };
// 十字上下: 上（down = false）は一つ前、下は次。
Mode Cycle(Mode, bool down);
// 実行範囲の一辺。L（grow = false）で −2、R で +2、1〜MaxRange。
int StepRange(int side, bool grow);
// その時の一辺（スポイトは 1）。
int RangeSide(int side, Mode);

struct Cell { int x = 0, y = 0; };
inline bool operator==(Cell a, Cell b) { return a.x == b.x && a.y == b.y; }
// 下画面の地図の欄（画素）と、1 マスの画素。×1 は村全体。
inline constexpr int MapX = 7, MapY = 7, MapW = 216, MapH = 168;
inline constexpr int Levels[] = {2, 4, 12, 24};
inline constexpr int LevelCount = 4;
// 今の見え方。at = 真ん中のマス（A・Y が使う所。カメラもここを映す）。地図の端では、見える所が止まり at だけが動く。
struct View {
    Cell at;
    int tile = 24, left = 0, top = 0, cols = 9, rows = 7;
    bool Has(int x, int y) const { return x >= left && y >= top && x < left + cols && y < top + rows; }
};
View MakeView(Cell at, int level);
// 両端を含む村のマスの四角。
struct Rect {
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    bool Has(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};
inline bool operator==(Rect a, Rect b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1; }

// 画素 → 見える所のマス座標（左上が 0, 0。整数部がマス）。
void TileCoord(const View &, int px, int py, float &fx, float &fy);
// 画素 → 村のマス。地図の外なら false。
bool TouchTile(const View &, int px, int py, Cell &out);
// 見える所のマス座標の 2 点を結ぶ線がまたぐマス（見える所の左上からの番号、地図の外も含む）を通る順に out へ。始めのマスを含む。
// 進むのは TraceSteps マスまで。書いた数を返す。
unsigned Trace(float ax, float ay, float bx, float by, Cell *out, unsigned capacity);
// 画素 → 最寄りの格子線の番号（村のマス。格子線 i = マス i の左・上の辺）。見える所の辺までに収める。
Cell GridAt(const View &, int px, int py);
// 2 本の格子線で囲む四角に丸ごと入るマス。幅か高さが 0 なら false。
bool RectFromGrid(Cell a, Cell b, Rect &out);
// マス at を中心に一辺 side の四角。
Rect CenterRange(Cell at, int side);
// 2 つの四角を囲む四角（A の押し続けで選択を広げる）。
Rect Bounding(Rect a, Rect b);
// 上画面に出す所（at の周りの Near × Near ± NearMargin）で、村の中か。
bool NearView(Cell at, int x, int y);
// 指の動き（画素）→ マスのずれ。四捨五入し、前のずれと 1 だけ違う時は境目から CarryHysteresis 以内なら前のまま。
int SnapAxis(float pixels, int tile, int previous);
// 選択のマスの印（村のマスごとに 1 ビット）。
struct SelectionMask {
    std::uint8_t bits[TilesX * TilesY / 8]{};
    bool Has(int x, int y) const {
        if (x < 0 || y < 0 || x >= TilesX || y >= TilesY) return false;
        const unsigned i = unsigned(y) * TilesX + unsigned(x);
        return (bits[i >> 3] >> (i & 7u)) & 1u;
    }
    void Set(int x, int y) {
        if (x < 0 || y < 0 || x >= TilesX || y >= TilesY) return;
        const unsigned i = unsigned(y) * TilesX + unsigned(x);
        bits[i >> 3] = std::uint8_t(bits[i >> 3] | (1u << (i & 7u)));
    }
    void Clear() { for (auto &b : bits) b = 0; }
};

// コマの種類（色）。Building は最後（>= で見分ける）。
enum class Chip : std::uint8_t { Item, Fgobj, Rock, Flower, Yellow, Buried, Design, Building, Count };
inline constexpr unsigned CategoryWeed = 9, CategoryRock = 10, CategoryWilted = 19, CategoryClover = 21, CategoryDesign = 24;
// アイテムの値（上位の旗ごと）から。category と flower はゲームの分類関数の結果。
Chip Classify(std::uint32_t value, unsigned category, bool flower);
bool IsEmpty(std::uint32_t value);
// スポイトで取るアイテム番号。上位の旗は別の設定に入れる。
std::uint16_t PickValue(std::uint32_t value);

// 上画面の印: at の周りの Near × Near のうち、中心から 5×5 の輪郭と中心を除いたマス（村の外は除く）。書いた数を返す（最大 Near × Near）。
unsigned MarkCells(Cell at, Cell *out);

// 真ん中のマスが動ける範囲（両端を含む）。
struct Bounds { int x0 = 0, y0 = 0, x1 = TilesX - 1, y1 = TilesY - 1; };
// アイテムのあるエーカーの範囲（エーカーの番号、両端を含む）から。おかしな値なら村全体。
Bounds BoundsFromAcres(int ax0, int ay0, int ax1, int ay1);
Cell Clamp(const Bounds &, Cell at);

// 上画面のカーソルと色付けを決める今の状態。
struct View3D {
    Mode mode = Mode::Place;
    Cell at; // 真ん中のマス
    bool finger = false; Cell finger_cell; // 指が地図のマスに触れている
    bool dragging = false;                 // 範囲を引いている途中
    bool name = false; Cell name_cell;     // 名前の吹き出しを出しているアイテムのマス
    bool selection = false; Rect selected; // 見せる選択（引いている途中は今の四角）
    const SelectionMask *mask = nullptr;   // 選択のマスの印（無ければ四角の中が全部。引いている途中は見ない）
    bool center = false; int side = 1;     // 真ん中の実行範囲を出すか・一辺（RangeSide 済み）
    bool carrying = false;                 // 持ち上げている（カーソルは行き先だけ、色付けは無し）
    const Cell *destinations = nullptr; unsigned destination_count = 0; // 持ち上げた物の行き先
    // 見せる選択のマスか（引いている途中は四角の全部、確定した範囲は印も見る）。
    bool ShownSelected(int x, int y) const {
        return selection && selected.Has(x, y) && (dragging || !mask || mask->Has(x, y));
    }
};
struct CursorCell { Cell cell; std::uint8_t dims = 0; }; // dims: 0 普通、1 実行範囲の真ん中以外
// 上画面のカーソルのマス（重複を足さない、MaxCursor まで）。マイデザインの薄さは呼ぶ側が DesignDims で足す。
unsigned CursorCells(const View3D &, CursorCell *out, unsigned capacity);
// マイデザインのマスの薄さ: 実行範囲の薄いのと重なれば 3、ほかは 2。
std::uint8_t DesignDims(std::uint8_t dims);
// 物体の色付けの種類。
enum class Tint : std::uint8_t { None, Red, Blue, White };
Tint TintAt(const View3D &, int x, int y);
} // namespace gohan::features::map_editor::rules
