// 何人かへの割り当て（game/villager_match）。
#include "game/villager_match.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace gohan::game::villager;
namespace {
Match<10, 160> match;
// 行ごとに全部の列を試した、一番小さい合計。割り当て無しは Never。
long long Best(const std::vector<std::vector<long long>> &cost, unsigned row, unsigned used) {
    if (row == cost.size()) return 0;
    long long best = match.Never + Best(cost, row + 1, used);
    for (unsigned j = 0; j < cost[row].size(); ++j)
        if (!(used >> j & 1) && cost[row][j] < match.Never) best = std::min(best, cost[row][j] + Best(cost, row + 1, used | 1u << j));
    return best;
}
void Random() {
    std::mt19937 random(1);
    for (int round = 0; round < 1500; ++round) {
        const unsigned rows = 1 + random() % 5, columns = random() % 7;
        std::vector<std::vector<long long>> cost(rows, std::vector<long long>(columns));
        for (auto &row : cost) for (auto &c : row) c = random() % 5 ? (long long)(random() % 20) << (round % 2 * 16) : match.Never;
        int out[10];
        match.Solve(rows, columns, [&](unsigned i, unsigned j) { return cost[i][j]; }, out);
        long long sum = 0;
        unsigned used = 0;
        for (unsigned i = 0; i < rows; ++i) {
            if (out[i] < 0) { sum += match.Never; continue; }
            assert(!(used >> out[i] & 1) && cost[i][out[i]] < match.Never);
            used |= 1u << out[i];
            sum += cost[i][out[i]];
        }
        assert(sum == Best(cost, 0, 0));
    }
}
// 地図の v が x を 1 つずつ受け持つ。1 人ずつ順に決めても、残りは変わらない事も見る。
std::vector<Cell> Share(const std::vector<std::string> &map) {
    std::vector<Cell> trees, people;
    for (int y = 0; y < int(map.size()); ++y) for (int x = 0; x < int(map[y].size()); ++x) {
        if (map[y][x] == 'x') trees.push_back({x, y});
        if (map[y][x] == 'v') people.push_back({x, y});
    }
    const auto open = [&](Cell c) { return c.y >= 0 && c.y < int(map.size()) && c.x >= 0 && c.x < int(map[c.y].size()) && map[c.y][c.x] != 'x' && map[c.y][c.x] != '#'; };
    static Finder finder;
    std::vector<Survey> surveys(people.size());
    for (unsigned i = 0; i < people.size(); ++i) {
        auto &s = surveys[i];
        for (const Cell tree : trees) s.cells[s.count++] = tree;
        s.Begin(people[i]);
        for (int f = 0; !s.Step(finder, people[i], open, [&](Cell cell, Cell) { return open(cell); }); ++f) assert(f < 100);
    }
    std::vector<Cell> result(people.size(), Cell{-1, -1});
    std::vector<unsigned> left;
    for (unsigned i = 0; i < people.size(); ++i) left.push_back(i);
    int first[10];
    match.Solve(unsigned(left.size()), unsigned(trees.size()), [&](unsigned i, unsigned j) -> long long { return surveys[i].To(trees[j]); }, first);
    long long total = 0, one_by_one = 0;
    for (const unsigned i : left) if (first[i] >= 0) total += surveys[i].To(trees[first[i]]);
    while (!left.empty()) {
        int out[10];
        match.Solve(unsigned(left.size()), unsigned(trees.size()), [&](unsigned i, unsigned j) -> long long { return surveys[left[i]].To(trees[j]); }, out);
        if (out[0] >= 0) {
            result[left[0]] = trees[out[0]];
            one_by_one += surveys[left[0]].To(trees[out[0]]);
            trees.erase(trees.begin() + out[0]);
        }
        left.erase(left.begin());
    }
    assert(total == one_by_one);
    return result;
}
} // namespace
int main() {
    Random();
    // 下の人は真ん中の木のとなりにもいるが、左の木を受け持ち、右上の人が真ん中の木を受け持つ。
    const auto pair = Share({"-xv", "xv-"});
    assert(pair[0] == (Cell{1, 0}) && pair[1] == (Cell{0, 1}));
    // 列に並んだ人は、となりの木へずれて分かれる。
    const auto row = Share({"x-x-x-x", "-------", "--v-v-v"});
    assert(row[0].x == 2 && row[1].x == 4 && row[2].x == 6);
    // 壁の向こうの近い木は、道が近い人に任せる。
    const auto wall = Share({"------------", "-v#x-----v--", "--#---------", "--#---------", "x-#---------", "--#---------"});
    assert(wall[0] == (Cell{0, 4}) && wall[1] == (Cell{3, 1}));
    // 人が余れば、近い人だけ。
    const auto spare = Share({"v----v-x"});
    assert(spare[0] == (Cell{-1, -1}) && spare[1] == (Cell{7, 0}));
    std::puts("villager match: ok");
}
