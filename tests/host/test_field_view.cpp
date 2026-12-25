// 屋外の画角: 場面の作り直し・場所ごとの元の値・OFF で戻す時の判断。
#include "game/field_view_rules.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>

using namespace gohan::game::field_view;

namespace {
constexpr float Town = 22 * RadiansPerDegree, Street = 29 * RadiansPerDegree, Wide = 40 * RadiansPerDegree;
struct Scene {
    std::uintptr_t camera;
    float original;
    Lens lens;
    unsigned writes = 0;
    Scene(std::uintptr_t at, float angle) : camera(at), original(angle), lens{50, 1750, angle, 1.667f} {}
    void Step(LensKeeper &keeper, bool want, float target) {
        Lens next{};
        if (!keeper.Next(camera, lens, original, want, target, next)) return;
        assert(next.near_clip == 50 && next.far_clip == 1750 && next.aspect == 1.667f); // 画角のほかは変えない
        lens = next;
        ++writes;
    }
};

void OnAndOff() {
    LensKeeper keeper;
    Scene town(0x1000, Town);
    town.Step(keeper, false, Wide);
    assert(town.writes == 0); // OFF のままなら触らない
    for (int i = 0; i < 3; ++i) town.Step(keeper, true, Wide);
    assert(town.lens.angle == Wide && town.writes == 1); // 同じ値を毎フレーム書かない
    town.Step(keeper, true, Street);
    assert(town.lens.angle == Street && town.writes == 2); // 途中で数を替える
    for (int i = 0; i < 3; ++i) town.Step(keeper, false, Street);
    assert(town.lens.angle == Town && town.writes == 3);
}

void SceneChange() {
    LensKeeper keeper;
    Scene town(0x1000, Town);
    town.Step(keeper, true, Wide);
    Lens unused{};
    assert(!keeper.Next(0, {}, 0, true, Wide, unused)); // 読み込みの間と屋内
    Scene street(0x1000, Street); // 同じ番地に作り直される事がある
    street.Step(keeper, true, Wide);
    assert(street.lens.angle == Wide);
    street.Step(keeper, false, Wide);
    assert(street.lens.angle == Street); // 商店街の元の値へ戻る（村の 22 度ではない）
}

void OffWhileAway() {
    LensKeeper keeper;
    Scene town(0x1000, Town);
    town.Step(keeper, true, Wide);
    Scene other(0x2000, Street);
    other.Step(keeper, false, Wide);
    assert(other.writes == 0 && other.lens.angle == Street); // 自分が書いていない物は戻さない
}

void UnsafeAngles() {
    LensKeeper keeper;
    Scene town(0x1000, Town);
    for (const float bad : {0.0f, -Wide, 180 * RadiansPerDegree, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        town.Step(keeper, true, bad);
        assert(town.writes == 0 && town.lens.angle == Town);
    }
    // メニューで選べる端の値と、何も決めていない時の値は使える
    assert(Safe(10 * RadiansPerDegree) && Safe(100 * RadiansPerDegree) && Safe(DefaultAngle * RadiansPerDegree));
    // 元の値が読めない時は、戻す値として 0 を書かない
    town.Step(keeper, true, Wide);
    town.original = 0;
    town.Step(keeper, false, Wide);
    assert(town.lens.angle == Wide);
    town.original = Town;
    town.Step(keeper, false, Wide);
    assert(town.lens.angle == Town);
}

void Zooms() {
    Zoom z;
    assert(z.Step(Town, 0) == 0); // 頼まれていなければ、何もしない
    float last = Town;
    for (int i = 0; i < 40; ++i) { const float a = z.Step(Town, Wide); assert(a >= last && a <= Wide && Safe(a)); last = a; }
    assert(last == Wide);
    int frames = 0;
    while (const float a = z.Step(Town, 0)) { assert(a < last && a > Town); last = a; assert(++frames < 60); }
    assert(z.Step(Town, 0) == 0);
    for (int i = 0; i < 40; ++i) assert(z.Step(Wide, Street) == 0); // もう広い時は、狭めない
    assert(z.Step(0, Wide) == 0); // 元の値が読めない
}
void Widths() {
    assert(WidthOf(Town, Town) == 1 && WidthOf(Town / 2, Town) == 1 && WidthOf(0, Town) == 1 && WidthOf(Wide, 0) == 1);
    const float w = WidthOf(Wide, Town);
    assert(w > 1.86f && w < 1.88f && WidthOf(Wide, Street) < w);
}
// 村の丸みと、斜め上からのカメラ
View Sloped(float distance, float degrees_down, bool round) {
    const float a = degrees_down * RadiansPerDegree;
    View v{96, 96, 96 + distance * std::sin(a), distance * std::cos(a), 0, 0};
    if (round) v.radius = 376.92f, v.degrees = 60.0f / 512;
    return v;
}
void Covers() {
    constexpr float Aspect = 5.0f / 3, Quarter = 1.5707963f;
    // ゲームの標準のカメラ（見下ろす角 57 度・距離 335・画角 22 度）で計算すると、ゲームの元の範囲とほぼ同じになる
    const auto tiles = [](float a, float b, float most) { return std::fabs(a - b) <= most * Tile; };
    const Cover seen = CoverOf(Sloped(335, 57, true), Town, Aspect), floor = CoverOf(Sloped(335, 57, true), Town, Aspect, false);
    assert(tiles(seen.side, Things.side, 1) && tiles(seen.back, Things.back, 1.5f) && tiles(seen.front, Things.front, 2));
    assert(floor.side < Land.side && floor.back < Land.back && floor.front < Land.front && tiles(floor.back, Land.back, 1.5f));

    for (const bool round : {true, false}) for (const float distance : {300.0f, 415.0f, 600.0f}) for (const float down : {22.0f, 35.0f, 57.0f, 75.0f}) for (int degrees = 22; degrees <= 80; degrees += 6) {
        const View v = Sloped(distance, down, round);
        const float angle = degrees * RadiansPerDegree;
        for (const Range &range : {Things, Land}) for (const float limit : {range.back, 20 * Tile, Farthest}) {
            const bool tall = range.cut > 0;
            const Cover c = CoverOf(v, angle, Aspect, tall, limit);
            if (!(c.side > 0)) continue;
            assert(c.back <= limit + 1);
            const Extra e = ExtraOf(v, angle, 0, Aspect, range, limit);
            const float side = range.side + e.left, back = range.back + e.back, front = range.front + e.front, cut = range.cut + e.cut;
            assert(e.left == e.right && side >= std::min(c.side, Farthest) && back >= c.back && front >= c.front && cut >= 0 && cut * Tile <= side);
            // 途中のどの列でも、画面に入る幅を覆っている（手前ほど狭める形で欠けない）
            for (float z = -c.back; z <= c.front; z += 16) {
                const Cover row = CoverOf(v, angle, Aspect, tall, -z);
                if (row.back > -z - 1 && row.back < -z + 1) assert(std::min(row.side, Farthest) <= side + 1);
            }
            assert(side - cut * Tile >= std::min(c.near_side, Farthest));
            // 真横・真後ろへ回すと、奥に要る広さが、その向きへ移る
            assert(range.front + ExtraOf(v, angle, 2 * Quarter, Aspect, range, limit).front >= c.back);
            assert(range.side + ExtraOf(v, angle, Quarter, Aspect, range, limit).left >= c.back);
        }
        // 奥を縮めても、近い所に要る手前の広さは変わらない
        assert(CoverOf(v, angle, Aspect, true, 14 * Tile).front == CoverOf(v, angle, Aspect).front);
    }
    // 平らにして低い角で見る時（実機で、地面の端が欠けた時の値）: 奥は元の範囲の倍以上要る
    const View low = Sloped(338, 22.2f, false);
    assert(CoverOf(low, 28 * RadiansPerDegree, Aspect, false).back > 16 * Tile && ExtraOf(low, 28 * RadiansPerDegree, 0, Aspect, Land).back > 8 * Tile);
    // 平らな地面なら、手前の端は紙の上で計算できる: 目の高さ ÷ tan(見下ろす角 + 画角の半分)。高さ 64 の物の頭まで入れる
    const View flat = Sloped(400, 45, false);
    const float height = 400 * std::sin(45 * RadiansPerDegree), away = 400 * std::cos(45 * RadiansPerDegree);
    const float edge = away - (height - 64) / std::tan((45 + 20) * RadiansPerDegree);
    const Cover c = CoverOf(flat, 40 * RadiansPerDegree, Aspect);
    assert(c.front >= edge - 16 && c.front <= edge + 16);
    // カメラの値がおかしい時は、広げない
    const Extra bad = ExtraOf(View{}, Wide, 0, Aspect, Things);
    assert(!bad.left && !bad.right && !bad.back && !bad.front && !bad.cut);
    // 奥をどこまで出すかの値
    assert(LimitOf(1, Things) == Things.back && LimitOf(2, Things) == Farthest && WantOf(Farthest, Land) == 2 && WantOf(0, Land) == 1);
    const float want = WantOf(20 * Tile, Things);
    assert(std::fabs(LimitOf(want, Things) - 20 * Tile) < 1);
}
void ReachGrowsAndStops() {
    constexpr std::uint32_t Room = 1000;
    Reach r;
    int frames = 0;
    float last = 1;
    while (r.Step(1.87f, 300, Room) < 1.87f) { assert(r.Now() > last && r.Now() - last < 0.03f); last = r.Now(); assert(++frames < 100); }
    assert(!r.Held() && r.Step(9, 300, Room) <= Reach::Most);
    for (int i = 0; i < 200; ++i) r.Step(9, 300, Room);
    assert(r.Now() == Reach::Most);
    assert(r.Step(1.2f, 300, Room) == 1.2f && r.Step(0.5f, 300, Room) == 1); // 画角を狭めたらすぐ縮む

    // 広げるほど量が増える村: 8 割の手前で落ち着き、行ったり来たりしない
    Reach full;
    const auto used = [](float k) { return std::uint32_t(300 * k * k); };
    std::uint32_t most = 0;
    for (int i = 0; i < 600; ++i) most = std::max(most, used(full.Step(2.5f, used(full.Now()), Room)));
    assert(most < 900);
    const float settled = full.Now();
    for (int i = 0; i < 600; ++i) assert(full.Step(2.5f, used(full.Now()), Room) == settled);
    assert(settled > 1.3f && used(settled) < 800 && full.Held());

    // 物の少ない所へ移ると、ゆっくり伸ばし直す
    for (int i = 0; i < 2000; ++i) full.Step(2, 100, Room);
    assert(full.Now() == Reach::Most && !full.Held());

    // 置き場の大きさが分からない時や、元の範囲でいっぱいの時は広げない
    Reach none;
    for (int i = 0; i < 50; ++i) assert(none.Step(2, 0, 0) == 1 && none.Step(2, 900, Room) == 1);
    full.Restart();
    assert(full.Now() == 1 && !full.Held());
}
} // namespace

int main() {
    Zooms();
    Widths();
    Covers();
    ReachGrowsAndStops();
    UnsafeAngles();
    OnAndOff();
    SceneChange();
    OffWhileAway();
    std::puts("field view: ok");
    return 0;
}
