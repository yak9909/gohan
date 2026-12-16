// 家具リスト: ページ送り・空きマスを探す順・品の並びの検査と引き方。
#include "game/page_slider.hpp"
#include "game/room_items.hpp"
#include "game/room_place_rules.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <utility>
#include <vector>
using gohan::game::PageSlider;
namespace place = gohan::game::room_place::rules;
namespace items = gohan::game::room_items;

static void Slider() {
    PageSlider s;
    s.Reset(288, 4, 0);
    assert(s.Current() == 0 && s.Position() == 0 && !s.RequestStep(true));
    // 8 画素に届くまでは押しているだけ。届いたら、それまでの分も動く。
    s.TouchStart(100);
    assert(!s.TouchMove(97) && s.Position() == 0);
    assert(s.TouchMove(90) && s.Position() == -10);
    assert(s.TouchMove(60) && s.Position() == -40);
    s.TouchEnd();
    float before = s.Position();
    s.Step();
    assert(s.Position() < before); // 勢いで滑る
    for (int i = 0; i < 200; ++i) s.Step();
    before = s.Position();
    s.Step();
    const int page = s.Current();
    assert(s.Position() == before && s.RequestStep(false));
    for (int i = 0; i < 200; ++i) s.Step();
    assert(s.Current() == page + 1 && std::fabs(s.Position() + 288 * (page + 1)) < 0.01f); // L/R はページの頭で止まる
    // 端より先へは行かない。枠はいつも今のページと両隣。
    s.Reset(288, 4, -10000);
    assert(s.Current() == 3 && s.Position() == -864 && !s.RequestStep(false));
    std::set<int> shown;
    for (int f = 0; f < PageSlider::Frames; ++f) {
        shown.insert(s.Page(f));
        assert(s.X(f) == s.Position() + 288 * s.Page(f));
        assert(s.Visible(f) == (s.Page(f) <= 3));
    }
    assert((shown == std::set<int>{2, 3, 4}));
    s.Reset(288, 1, 0); // 1 ページなら引けない
    s.TouchStart(100);
    assert(!s.TouchMove(0) && s.Position() == 0);
}
static void Floor() {
    const place::Bounds room{2, 3, 9, 10};
    // どこにも置けなければ諦める。部屋の全部のマスを試している。
    for (unsigned q = 0; q < 4; ++q) {
        std::set<std::pair<int, int>> tried;
        const auto none = place::SearchFloor(5, 6, room, q, [&](int x, int z) { tried.insert({x, z}); return false; });
        assert(!none.found);
        for (int x = room.min_x; x <= room.max_x; ++x)
            for (int z = room.min_z; z <= room.max_z; ++z) assert(tried.count({x, z}));
    }
    // 起点が外でも中へ収めて始める。初めのマスは向きで決まる。
    auto any = place::SearchFloor(5, 99, room, 2, [](int, int) { return true; });
    assert(any.found && any.x == 5 && any.z == 10);
    assert(!place::SearchFloor(0, 0, {1, 1, 0, 0}, 0, [](int, int) { return true; }).found);
}
static void Wall() {
    const place::Bounds room{2, 3, 9, 10};
    for (unsigned preferred = 0; preferred < 16; ++preferred) {
        std::vector<unsigned> order;
        std::set<std::pair<int, int>> tried;
        const auto none = place::SearchWall(5, 6, room, preferred, [&](int x, int z, unsigned rotation) {
            order.push_back(rotation);
            tried.insert({x, z});
            return false;
        });
        assert(!none.found && !order.empty());
        if (preferred) assert(preferred & (1u << order.front())); // 見えている壁から
        for (int x = room.min_x; x <= room.max_x; ++x) assert(tried.count({x, room.min_z - 1}) && tried.count({x, room.max_z + 1}));
        for (int z = room.min_z; z <= room.max_z; ++z) assert(tried.count({room.min_x - 1, z}) && tried.count({room.max_x + 1, z}));
    }
    const auto hit = place::SearchWall(5, 6, room, 1u << 3, [](int x, int, unsigned) { return x == 10; });
    assert(hit.found && hit.x == 10 && hit.z == 6 && hit.rotation == 3);
}
static gohan::core::files::Buffer Bytes(const std::vector<unsigned char> &data) {
    gohan::core::files::Buffer b;
    b.size = data.size();
    b.data.reset(new unsigned char[data.size() + 1]);
    std::memcpy(b.data.get(), data.data(), data.size());
    return b;
}
static void Items() {
    std::vector<unsigned char> data;
    const auto half = [&](unsigned v) { data.push_back(v & 0xFF); data.push_back(v >> 8 & 0xFF); };
    const auto icon = [&](const char *name) { char text[32]{}; std::strcpy(text, name); data.insert(data.end(), text, text + 32); };
    for (char c : {'G', 'O', 'H', 'I', 'T', 'E', 'M', '\0'}) data.push_back(c);
    const unsigned size = 24 + 8 + 2 * 36 + 20 * 4;
    for (unsigned v : {1u, 1u, 2u, 20u, 15u, 0u, size, 0u}) half(v);
    data.push_back(1); data.push_back(0); half(0); half(2); half(0); // 家具の 1 つ目のタブ: 小分類 2 つ
    half(0); half(17); icon("a.bclim");
    half(17); half(3); icon("b.bclim");
    for (unsigned i = 0; i < 20; ++i) { half(100 + i); half(200 + i); }
    assert(data.size() == size);

    items::Table table;
    assert(table.Load(Bytes(data)) && table);
    assert(!table.Find(items::Window::Wall, 0) && !table.Find(items::Window::Furniture, 1));
    const auto &tab = *table.Find(items::Window::Furniture, 0);
    assert(table.Pages(tab) == 3 && table.FirstPage(tab, 1) == 2);
    assert(table.Locate(tab, 1).kind == 0 && table.Locate(tab, 1).page == 1 && table.Locate(tab, 2).kind == 1);
    assert(table.Locate(tab, 3).kind == -1 && table.Locate(tab, -1).kind == -1);
    assert(table.At(tab, 0, 14)->id == 214 && table.At(tab, 1, 1)->icon == 116 && !table.At(tab, 1, 2));
    assert(table.At(tab, 2, 2)->id == 219 && !table.At(tab, 2, 3) && !table.At(tab, 0, 15) && !table.At(tab, 5, 0));

    auto broken = data; broken.pop_back();
    assert(!table.Load(Bytes(broken)) && !table);
    broken = data; broken[24 + 4] = 3; // タブの小分類がはみ出す
    assert(!table.Load(Bytes(broken)));
    broken = data; broken[24 + 8 + 2] = 21; // 品がはみ出す
    assert(!table.Load(Bytes(broken)));
    assert(!table.Load({}));
}
int main() {
    Slider();
    Floor();
    Wall();
    Items();
    std::puts("room catalog: ok");
    return 0;
}
