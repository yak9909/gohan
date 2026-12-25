#pragma once
#include "game/switch_watch.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>

// 村の区画（7×6）の番号を替える決まり。ゲームの呼び出しは terrain.cpp。ここは PC で試験する。
namespace gohan::game::terrain {
inline constexpr unsigned Width = 7, Height = 6, Cells = Width * Height, Numbers = 0x109, TilesPerAcre = 16;
using Map = std::array<std::uint16_t, Cells>;
inline constexpr unsigned At(unsigned x, unsigned y) { return x + Width * y; }
// ゲームが番号を名指しで探す区画（外周の通り道。左右に 1 つずつ種類がある）。
inline bool IsPassage(std::uint16_t n) { return n == 0x9B || n == 0xA5; }
// ゲームは左の列の上から 2 つ目の種類で、海が左右どちらにあるかを決める。
inline constexpr unsigned SideCell = At(0, 1);
inline constexpr std::uint8_t EdgeKind = 14; // 外周の崖など

// 名前で、村で絵が読まれる区画か（島・商店街・催し・キャンプ場を除く）。
inline bool ForTown(const char *name) {
    if (!name || std::strncmp(name, "grd_", 4)) return false;
    const char *k = name + 4;
    if (!std::strncmp(k, "O_demo", 6) || !std::strncmp(k, "Ex", 2)) return false;
    return *k == 'F' || *k == 'R' || *k == 'M' || *k == 'E' || *k == 'O';
}
enum Caution : unsigned { NoCaution = 0, Passage = 1, SeaSide = 2 };
// 替える前に知らせる理由。kind は番号ごとの種類。建物がある事は知らせない。
template <class KindOf> unsigned Cautions(unsigned cell, std::uint16_t from, std::uint16_t to, KindOf kind) {
    unsigned out = NoCaution;
    if (IsPassage(from) != IsPassage(to)) out |= Passage;
    if (cell == SideCell && (kind(from) == EdgeKind) != (kind(to) == EdgeKind)) out |= SeaSide;
    return out;
}
// 42 区画のモデルは、決まった大きさのメモリに同時に載る。1 つごとに、そろえと管理の分を足して見積もる。
inline constexpr std::uint32_t ModelMemory = 0x16B800, PerModel = 256;
inline std::uint32_t Needed(std::span<const std::uint32_t, Cells> sizes) {
    std::uint32_t sum = 0;
    for (const auto size : sizes) sum += (size + 127) / 128 * 128 + PerModel;
    return sum;
}
// 立てるマスのうち、一番近い物。自分のマスが立てるなら、動かない。外周の区画は選ばない。
struct Tile { int x, y; };
template <class CanStand> bool NearestTile(Tile here, CanStand can_stand, Tile &out) {
    constexpr int First = TilesPerAcre, EndX = (Width - 1) * TilesPerAcre, EndY = (Height - 1) * TilesPerAcre;
    int best = -1;
    // 四角い輪を広げていく。輪の番号の 2 乗が、見つけた物までの距離の 2 乗を超えたら、もっと近い物は無い。
    for (int ring = 0; ring < int(Width * TilesPerAcre) && (best < 0 || ring * ring < best); ++ring)
        for (int dy = -ring; dy <= ring; ++dy) for (int dx = -ring; dx <= ring; dx += (dy == -ring || dy == ring || !ring) ? 1 : 2 * ring) {
            const Tile t{here.x + dx, here.y + dy};
            const int far = dx * dx + dy * dy;
            if (t.x < First || t.x >= EndX || t.y < First || t.y >= EndY || (best >= 0 && far >= best) || !can_stand(t)) continue;
            best = far;
            out = t;
        }
    return best >= 0;
}
// 前の地形の控え。別の村の物を書き戻さないよう、住人の村の印も入れる。
struct Backup {
    static constexpr std::uint32_t Mark = 0x31545247; // "GRT1"
    static constexpr unsigned IdentityBytes = 20;
    std::uint32_t mark = Mark;
    std::array<std::uint8_t, IdentityBytes> town{};
    Map map{};
};
static_assert(sizeof(Backup) == 108);
inline bool Usable(const Backup &b, std::span<const std::uint8_t, Backup::IdentityBytes> town) {
    if (b.mark != Backup::Mark || std::memcmp(b.town.data(), town.data(), town.size())) return false;
    for (const auto n : b.map) if (n >= Numbers) return false;
    return true;
}
// 部屋を移る間に 1 回だけ書く。それまでは何も変えない。
enum class Event { None, Done, Cancelled, Broken }; // Broken: 番号は書いたが、部屋を読み直せず、地面が欠けている
template <class Game> class Swap {
  public:
    explicit Swap(Game game = {}) : game_(game) {}
    bool Busy() const { return waiting_; }
    // 部屋の移動を頼めたら true。
    bool Start(const Map &map) {
        if (waiting_ || !game_.Leave()) return false;
        map_ = map;
        frames_ = 0;
        return waiting_ = true;
    }
    Event Step() {
        if (!waiting_) return Event::None;
        switch_watch::Sample s;
        // 要求が消えたら、新しい部屋が作られ始めている。もう書かない。
        if (++frames_ > TimeLimit || !game_.Read(s) || s[switch_watch::Requested] == 0xFFFF) return End(Event::Cancelled);
        if (!switch_watch::Between(s)) return Event::None;
        return End(game_.Write(map_) ? Event::Done : Event::Cancelled);
    }
  private:
    static constexpr unsigned TimeLimit = 1800;
    Event End(Event e) { waiting_ = false; return e; }
    Game game_;
    Map map_{};
    unsigned frames_ = 0;
    bool waiting_ = false;
};

// 1 マスの記録は 10 バイトで、初めの 4 語の下位 5 ビットが四隅の高さ。2 つの区画で、そのマスの高さが同じか。
inline constexpr unsigned TileBytes = 10;
inline bool SameHeight(const std::uint8_t *a, const std::uint8_t *b, unsigned x, unsigned y) {
    const unsigned at = TileBytes * (x + TilesPerAcre * y);
    for (unsigned corner = 0; corner < 4; ++corner) if ((a[at + corner * 2] ^ b[at + corner * 2]) & 0x1F) return false;
    return true;
}
// 部屋にいるまま替える。流れ: 描くのをやめる → 描き終わるのを待つ → 番号を書いて古い区画を捨てる → 1 つずつ読ませる → 影と足元の物。
// 書く前なら元に戻せる。書いた後に続けられなくなったら、読ませないまま止まり、部屋の読み直しに任せる。
enum class LiveEvent { None, Done, Cancelled, NeedsReload };
enum class CellState { Waiting, Ready, Failed };
template <class Game> class LiveSwap {
  public:
    static constexpr unsigned RetireFrames = 4, LoadLimit = 600;
    explicit LiveSwap(Game game = {}) : game_(game) {}
    bool Busy() const { return stage_ != Stage::Idle; }
    // sizes: 新しいモデルの大きさ。替わる区画が無ければ false。
    bool Start(const Map &now, const Map &map, std::span<const std::uint32_t, Cells> sizes) {
        if (Busy()) return false;
        count_ = 0;
        for (unsigned i = 0; i < Cells; ++i) if (now[i] != map[i]) order_[count_++] = std::uint8_t(i);
        if (!count_) return false;
        // 大きい物から読む。小さい物を先に置くと、続いた空きが足りなくなりやすい。
        std::sort(order_.begin(), order_.begin() + count_, [&](unsigned a, unsigned b) { return sizes[a] != sizes[b] ? sizes[a] > sizes[b] : a < b; });
        std::copy(sizes.begin(), sizes.end(), sizes_.begin());
        map_ = map;
        frames_ = 0;
        game_.Hide(Changed());
        stage_ = Stage::Hidden;
        return true;
    }
    LiveEvent Step() {
        if (stage_ == Stage::Idle) return LiveEvent::None;
        if (!game_.Alive()) { // 部屋が片付いた。書いた後なら、次の部屋が新しい番号で作られる
            const bool written = stage_ == Stage::Loading;
            game_.Forget();
            return End(written ? LiveEvent::Done : LiveEvent::Cancelled);
        }
        if (stage_ == Stage::Hidden) {
            if (game_.Leaving()) return Undo();
            if (++frames_ < RetireFrames) return LiveEvent::None;
            if (!game_.Write(map_)) return Undo();
            game_.Destroy(Changed());
            stage_ = Stage::Loading;
            next_ = 0;
            asked_ = false;
        }
        const unsigned cell = order_[next_];
        if (!asked_) {
            if (!game_.Fits(sizes_[cell])) return End(LiveEvent::NeedsReload);
            game_.Allow(cell);
            asked_ = true;
            frames_ = 0;
            return LiveEvent::None;
        }
        const auto state = game_.State(cell);
        if (state == CellState::Failed || (state == CellState::Waiting && ++frames_ > LoadLimit)) return End(LiveEvent::NeedsReload);
        if (state == CellState::Waiting) return LiveEvent::None;
        asked_ = false;
        if (++next_ < count_) return LiveEvent::None;
        game_.Finish(Changed());
        game_.Forget();
        return End(LiveEvent::Done);
    }
  private:
    enum class Stage { Idle, Hidden, Loading };
    std::span<const std::uint8_t> Changed() const { return {order_.data(), count_}; }
    LiveEvent Undo() { game_.Show(Changed()); game_.Forget(); return End(LiveEvent::Cancelled); }
    LiveEvent End(LiveEvent e) { stage_ = Stage::Idle; return e; }
    Game game_;
    Map map_{};
    std::array<std::uint32_t, Cells> sizes_{};
    std::array<std::uint8_t, Cells> order_{};
    unsigned count_ = 0, next_ = 0, frames_ = 0;
    bool asked_ = false;
    Stage stage_ = Stage::Idle;
};
} // namespace gohan::game::terrain
