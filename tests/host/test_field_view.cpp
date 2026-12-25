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
} // namespace

int main() {
    UnsafeAngles();
    OnAndOff();
    SceneChange();
    OffWhileAway();
    std::puts("field view: ok");
    return 0;
}
