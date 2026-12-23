// 広い範囲の道探し（game/villager_finder）と、立つ所の選び方（game/villager_places）、歩き（game/villager_walk）への組み込み。
#include "game/villager_places.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace gohan::game::villager;
namespace {
std::vector<std::string> field;
int opens = 0, game_paths = 0;
bool Open(Cell cell) {
    ++opens;
    return cell.y >= 0 && cell.y < int(field.size()) && cell.x >= 0 && cell.x < int(field[0].size()) && field[cell.y][cell.x] != '#';
}
Finder finder;
Cell here;
// 1 フレームに調べる量を守りながら、終わるまで回す。
template <class Goal> Finder::Result Search(Cell start, Goal goal, int *frames = nullptr) {
    for (int i = 1;; ++i) {
        opens = 0;
        const auto result = finder.Step(&here, start, Open, goal);
        assert(opens <= int(Finder::Budget) + 24 && i < 100);
        if (result != Finder::Result::Busy) { if (frames) *frames = i; return result; }
    }
}
void Paths() {
    // 川と 1 つの橋。遠くても、一番短い道。
    field.assign(60, std::string(100, '.'));
    for (int x = 0; x < 100; ++x) field[30][x] = '#';
    field[30][40] = '.';
    const Cell to{20, 40};
    int frames = 0;
    assert(Search({20, 20}, [&](Cell cell) { return cell == to; }, &frames) == Finder::Result::Found && frames > 1 && finder.Goal() == to);
    Cell path[200];
    const unsigned length = finder.Path(path, 200);
    Cell at{20, 20};
    for (unsigned i = 0; i < length; ++i) {
        assert(std::abs(path[i].x - at.x) <= 1 && std::abs(path[i].y - at.y) <= 1 && !(path[i] == at) && Open(path[i]));
        if (path[i].x != at.x && path[i].y != at.y) assert(Open({path[i].x, at.y}) && Open({at.x, path[i].y})); // 角を抜けない
        at = path[i];
    }
    assert(at == to && length <= 44);           // 橋まで横に 20、戻りも 20。縦はその間に進む
    Cell head[5];
    assert(finder.Path(head, 5) == 5 && head[0] == path[0] && head[4] == path[4]); // 入り切らない時は、手前から
    // 渡れなければ、無いと分かる。
    field[30][40] = '#';
    assert(Search({20, 20}, [&](Cell cell) { return cell == to; }) == Finder::Result::None);
    assert(Finder::InReach({0, 0}, {32, -32}) && !Finder::InReach({0, 0}, {33, 0}));
    // ほかの人が使っている間は待ち、途中でやめた人の分はもらう。
    int other = 0;
    const auto never = [](Cell) { return false; };
    assert(finder.Step(&other, {50, 10}, Open, never) == Finder::Result::Busy);
    int waited = 0;
    while (finder.Step(&here, {20, 20}, Open, [](Cell cell) { return cell == Cell{21, 20}; }) == Finder::Result::Busy) assert(++waited < 40);
    assert(waited >= int(Finder::StealAfter) - 1);
}
const WalkPort walk{
    [] { return false; }, [] {}, [] { return true; }, [] {}, [] { return false; }, [](Cell) { ++game_paths; return true; }, [] { return here; },
    [](Cell &) { return false; }, [](Cell to) { here = to; }, Open, [](Cell) { return false; }, [](Cell) { return false; },
    [](Cell) { return 0.0f; }, [] { return 20u; }, &finder,
};
bool good(Cell) { return true; }
bool CanStand(Cell cell, Cell) { return Open(cell); }
Places::Result Choose(Places &places, bool in_order = false) {
    for (int i = 0; i < 400; ++i) if (const auto result = places.Step(walk, in_order, good, CanStand); result != Places::Result::Busy) return result;
    assert(false);
    return Places::Result::Busy;
}
void Choices() {
    field.assign(60, std::string(100, '.'));
    // 上から近付いたら、上に立つ。下へ回り込まない。
    here = {50, 10};
    field[20][50] = '#';
    Places places;
    places.targets[0] = {50, 20}; places.count = 1;
    assert(Choose(places) == Places::Result::Found && places.Stand() == (Cell{50, 19}));
    // 次に頼むと、別の側。4 つ試したら終わり。
    for (int i = 0; i < 3; ++i) assert(Choose(places) == Places::Result::Found && !(places.Stand() == (Cell{50, 19})));
    assert(Choose(places) == Places::Result::None);
    // 川の向こうの近い物より、歩いて近い物。
    for (int x = 0; x < 100; ++x) field[13][x] = '#';
    field[13][70] = '.';
    field[20][50] = '.'; field[15][50] = '#'; field[5][60] = '#';
    places = {};
    places.targets[0] = {50, 15}; places.targets[1] = {60, 5}; places.count = 2;
    assert(Choose(places) == Places::Result::Found && places.Target() == (Cell{60, 5}));
    // 順を守る時は、遠くても先の物から。
    places = {};
    places.targets[0] = {50, 15}; places.targets[1] = {60, 5}; places.count = 2;
    assert(Choose(places, true) == Places::Result::Found && places.Target() == (Cell{50, 15}));
    // 先の物が道探しの範囲より遠くても、後の近い物を先に選ばない。
    places = {};
    places.targets[0] = {90, 5}; places.targets[1] = {60, 5}; places.count = 2;
    assert(Choose(places, true) == Places::Result::Found && places.Target() == (Cell{90, 5}));
    assert(Choose(places) == Places::Result::Found && places.Target() == (Cell{60, 5}));
}
void Walking() {
    // 広い範囲の道は、ゲームの経路を使わず、まっすぐ着く。
    field.assign(60, std::string(100, '.'));
    here = {30, 30};
    game_paths = 0;
    Walk step;
    step.Begin({55, 45});
    int moves = 0;
    for (int i = 0; i < 400 && step.Busy(); ++i) { const Cell before = here; step.Step(walk); moves += !(here == before); }
    assert(step.Get() == Walk::State::Arrived && here == (Cell{55, 45}) && moves == 25 && !game_paths);
    // 範囲の外は、ゲームの経路に任せる。
    here = {5, 30};
    step.Begin({80, 30});
    for (int i = 0; i < 40 && !game_paths; ++i) step.Step(walk);
    assert(game_paths == 1);
}
} // namespace
int main() {
    Paths();
    Choices();
    Walking();
    std::puts("villager finder: ok");
}
