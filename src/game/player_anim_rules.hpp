#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

// 自分のアニメの記録と、番号ごとの速さ。ゲームには触れない。PC で試験する。
namespace gohan::game::player_anim {
inline constexpr std::uint16_t Count = 0x276; // 番号の数。これ以上は「無し」
struct Rule {
    std::uint16_t id = 0;
    float rate = 1;   // 元の速さに掛ける
    float start = -1; // 0 以上なら、このコマから始める
};
// 新しい順。同じ番号は 1 つだけ残す。
class History {
  public:
    static constexpr std::size_t Max = 64;
    void Add(std::uint16_t id) {
        if (id >= Count) return;
        const auto at = std::find(list_.begin(), list_.end(), id);
        if (at != list_.end()) list_.erase(at);
        list_.insert(list_.begin(), id);
        if (list_.size() > Max) list_.pop_back();
    }
    const std::vector<std::uint16_t> &All() const { return list_; }

  private:
    std::vector<std::uint16_t> list_;
};
class Rules {
  public:
    static constexpr std::size_t Max = 32;
    const Rule *Find(std::uint16_t id) const {
        const auto at = std::find_if(list_.begin(), list_.end(), [id](const Rule &r) { return r.id == id; });
        return at == list_.end() ? nullptr : &*at;
    }
    bool Set(const Rule &rule) {
        if (rule.id >= Count || !(rule.rate > 0)) return false; // 速さ 0 は、終わりを待つ動作から出られなくなる
        const auto at = std::find_if(list_.begin(), list_.end(), [&](const Rule &r) { return r.id == rule.id; });
        if (at != list_.end()) { *at = rule; return true; }
        if (list_.size() >= Max) return false;
        list_.push_back(rule);
        return true;
    }
    bool Remove(std::uint16_t id) { return std::erase_if(list_, [id](const Rule &r) { return r.id == id; }) != 0; }
    void Clear() { list_.clear(); }
    std::size_t Size() const { return list_.size(); }

  private:
    std::vector<Rule> list_;
};
// オノとスコップを、振ってすぐ当てる。当たり・音・粒は「決まったコマを通った時」に出るので、速くしても抜けない。
// 0x5D 振る → 0x5E 返事を待つ（12 コマのくり返し）→ 0x5F 当たる（9 コマ目）。スコップは 0x47・0x48（16 コマ）・0x49（5・7・10 コマ目）。
// くり返しの速さは 1 周より小さくする。少しでも超えると 1 回に 1 コマずつしか進まず、元より遅くなる。
inline constexpr Rule QuickTools[] = {{0x5D, 4}, {0x5E, 6}, {0x5F, 4, 9}, {0x47, 6}, {0x48, 8}, {0x49, 10}};
} // namespace gohan::game::player_anim
