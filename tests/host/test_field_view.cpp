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
    constexpr float Aspect = 5.0f / 3;
    for (const bool round : {true, false}) for (const float distance : {300.0f, 415.0f, 600.0f}) for (const float down : {30.0f, 45.0f, 60.0f}) {
        const View v = Sloped(distance, down, round);
        Cover last = CoverOf(v, Town, Aspect);
        assert(last.side > 0 && last.near_side > 0 && last.near_side <= last.side);
        for (int degrees = 24; degrees <= 100; degrees += 4) { // 画角を広げるほど、どの向きにも広くなる
            const Cover c = CoverOf(v, degrees * RadiansPerDegree, Aspect);
            assert(c.side >= last.side && c.back >= last.back && c.front >= last.front);
            last = c;
            const Extra e = ExtraOf(v, degrees * RadiansPerDegree, 0, v, Town, Aspect);
            assert(e.left >= 0 && e.left <= 40 * 32 && e.left == e.right && e.back >= 0 && e.back <= 40 * 32 && e.front >= 0 && e.front <= 40 * 32 && e.cut >= -4.5f);
            // 真横・真後ろへ回すと、奥に要る広さが、その向きへ移る
            constexpr float Quarter = 1.5707963f;
            const Extra behind = ExtraOf(v, degrees * RadiansPerDegree, 2 * Quarter, v, Town, Aspect), beside = ExtraOf(v, degrees * RadiansPerDegree, Quarter, v, Town, Aspect);
            const Cover narrow = CoverOf(v, Town, Aspect);
            const auto near = [](float a, float b) { return std::fabs(a - b) < 1; };
            assert(near(behind.front, std::clamp(c.back - narrow.front, 0.0f, 1280.0f)) && near(beside.left, std::clamp(c.back - narrow.side, 0.0f, 1280.0f)));
        }
        const Extra none = ExtraOf(v, Town, 0, v, Town, Aspect);
        assert(!none.left && !none.right && !none.back && !none.front && !none.cut);
    }
    // 平らな地面なら、手前の端は紙の上で計算できる: 目の高さ ÷ tan(見下ろす角 + 画角の半分)。高さ 64 の物の頭まで入れる
    const View flat = Sloped(400, 45, false);
    const float height = 400 * std::sin(45 * RadiansPerDegree), away = 400 * std::cos(45 * RadiansPerDegree);
    const float edge = away - (height - 64) / std::tan((45 + 20) * RadiansPerDegree);
    const Cover c = CoverOf(flat, 40 * RadiansPerDegree, Aspect);
    assert(c.front >= edge - 16 && c.front <= edge + 16);
    // 手前に要る広さは、映る幅の倍率より大きく増える（同じ倍率で広げていた時に、手前の物が消えて見えた理由）
    const Cover narrow = CoverOf(flat, Town, Aspect), wide = CoverOf(flat, 60 * RadiansPerDegree, Aspect);
    assert(wide.front > narrow.front * 1.5f);
    // カメラの値がおかしい時は、広げない
    const Extra bad = ExtraOf(View{}, Wide, 0, View{}, Town, Aspect);
    assert(!bad.left && !bad.right && !bad.back && !bad.front && !bad.cut);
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

    // 置き場の大きさが分からない時や、元の範囲でいっぱいの時は広げない
    Reach none;
    for (int i = 0; i < 50; ++i) assert(none.Step(2, 0, 0) == 1 && none.Step(2, 900, Room) == 1);
    full.Restart();
    assert(full.Now() == 1 && !full.Held());
}
} // namespace

int main() {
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
