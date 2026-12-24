#pragma once
#include "game/switch_watch.hpp"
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
enum Caution : unsigned { NoCaution = 0, Passage = 1, SeaSide = 2, Building = 4 };
// 替える前に知らせる理由。kinds は番号ごとの種類、buildings はその区画に建物があるか。
template <class KindOf> unsigned Cautions(unsigned cell, std::uint16_t from, std::uint16_t to, KindOf kind, bool building) {
    unsigned out = building ? Building : NoCaution;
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
enum class Event { None, Done, Cancelled };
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
} // namespace gohan::game::terrain
