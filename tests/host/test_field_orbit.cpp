// 屋外のカメラをプレイヤー中心に回す計算。
#include "game/field_orbit_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::field_orbit;

namespace {
bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }
constexpr Curve Town{376.92f, 60.0f / 512};
constexpr Pose Base{45 * Degree, 0, 300};
} // namespace

int main() {
    // 丸みを無くした時の見かけ: 丸い座標で、見ている所から目への向きと同じ
    const Pose flat = Straighten(Base, 128, Town);
    assert(flat.pitch > 24 * Degree && flat.pitch < 28 * Degree && flat.distance > 320 && flat.distance < 350 && flat.yaw == 0);
    const Pose same = Straighten(Base, 128, Curve{});
    assert(same.pitch == Base.pitch && same.distance == Base.distance);
    const Pose gentle = Straighten(Base, 128, Curve{376920, 57.29578f / 376920}); // 丸みがほとんど無ければ、変わらない
    assert(Near(gentle.pitch, Base.pitch) && Near(gentle.distance, Base.distance, 1));

    // 触らなければ、元のまま
    Orbit o;
    for (int i = 0; i < 30; ++i) o.Step({}, true, Base);
    assert(!o.Moved());
    Pose p = o.Apply(Base);
    assert(p.pitch == Base.pitch && p.yaw == 0 && p.distance == Base.distance);

    // 押し続けると回り、1 周しても続く。離すとすぐ止まる
    float last = 0, total = 0;
    for (int i = 0; i < 300; ++i) {
        o.Step({.turn = 1}, true, Base);
        const float yaw = o.Apply(Base).yaw;
        float step = yaw - last;
        if (step < -1) step += FullTurn;
        assert(step >= 0 && step <= 3.01f * Degree && std::fabs(yaw) <= FullTurn / 2 + 0.001f);
        total += step;
        last = yaw;
    }
    assert(total > FullTurn * 2);
    for (int i = 0; i < 10; ++i) o.Step({}, true, Base);
    last = o.Apply(Base).yaw;
    o.Step({}, true, Base);
    assert(o.Apply(Base).yaw == last);

    // 角と距離は端で止まり、反対へ押せばすぐ戻り始める
    for (int i = 0; i < 500; ++i) o.Step({.tilt = -1, .zoom = 1}, true, Base);
    p = o.Apply(Base);
    assert(Near(p.pitch, Orbit::LeastPitch) && Near(p.distance, Orbit::MostDistance, 1));
    for (int i = 0; i < 20; ++i) o.Step({.tilt = 1, .zoom = -1}, true, Base);
    assert(o.Apply(Base).pitch > p.pitch + 5 * Degree && o.Apply(Base).distance < p.distance - 100);
    for (int i = 0; i < 500; ++i) o.Step({.tilt = 1, .zoom = -1}, true, Base);
    p = o.Apply(Base);
    assert(Near(p.pitch, Orbit::MostPitch) && Near(p.distance, Orbit::LeastDistance, 1));

    // 会話などの間は元のカメラへ譲り、終わると戻る
    for (int i = 0; i < 16; ++i) o.Step({}, false, Base);
    assert(!o.Moved() && Near(o.Apply(Base).pitch, Base.pitch, 0.0001f));
    for (int i = 0; i < 16; ++i) o.Step({}, true, Base);
    assert(Near(o.Apply(Base).pitch, Orbit::MostPitch));

    // 元へ戻す
    o.Step({.reset = true}, true, Base);
    for (int i = 0; i < 60; ++i) o.Step({}, true, Base);
    assert(!o.Moved());

    assert(ToUnits(90 * Degree) == 0x4000 && ToUnits(-90 * Degree) == 0xC000 && Near(FromUnits(0x2000), 45 * Degree));
    std::puts("field_orbit OK");
}
