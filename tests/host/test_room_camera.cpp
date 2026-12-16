// 室内カメラ: 押し続けの加減速・端での止まり方・曲線のつながり・スライドパッドの向き。
#include "game/room_camera_rules.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace gohan::game::room_camera::rules;

int main() {
    State s{0, 0, 1.0f, 0x1234};
    // 何も押さなければ動かない。位置 1 はゲームの普通の距離。
    for (int i = 0; i < 60; ++i) Step(s, 0);
    assert(s.yaw == 0x1234 && s.zoom == 1.0f);
    const auto start = Sample(s);
    assert(start.distance == 330.0f && start.y == 0.0f && start.pitch == 6371 && start.yaw == 0x1234);

    // 左右: 5 フレームで最高の速さ（1 フレーム 3 度）。離すと 10 フレームで止まる。
    s.yaw = 0;
    for (int i = 0; i < 5; ++i) Step(s, HeldRight);
    assert(s.yaw_velocity == 1.0f);
    const auto before = s.yaw;
    Step(s, HeldRight);
    assert(s.yaw - before == 546); // 3 度
    for (int i = 0; i < 11; ++i) Step(s, 0);
    assert(s.yaw_velocity == 0.0f);
    // 左で 0 をまたぐ。左と右を一緒に押した時は左。
    s.yaw = 0;
    Step(s, HeldLeft | HeldRight);
    assert(s.yaw > 0x8000);

    // 下を押し続けると遠い端（3）、上で近い端（0）。端を越えず、着く前に減速する。
    s = {0, 0, 1.0f, 0};
    float fastest = 0;
    for (int i = 0; i < 200; ++i) {
        Step(s, HeldDown);
        assert(s.zoom >= 0.0f && s.zoom <= 3.0f);
        if (s.zoom_velocity > fastest) fastest = s.zoom_velocity;
    }
    assert(fastest == 1.0f && s.zoom > 2.9f && std::fabs(s.zoom_velocity) < 0.5f);
    for (int i = 0; i < 300; ++i) {
        Step(s, HeldUp);
        assert(s.zoom >= 0.0f && s.zoom <= 3.0f);
    }
    assert(s.zoom < 0.1f);

    // 曲線は 4 点を通り、区間の境でつながる（角は切り捨ての分だけずれてよい）。
    const float distance[4] = {220, 330, 500, 500};
    const int pitch[4] = {5097, 6371, 10922, 1820};
    for (int i = 0; i < 4; ++i) {
        const auto at = Sample({0, 0, float(i), 0});
        assert(at.distance == distance[i] && at.pitch == pitch[i]);
        if (!i) continue;
        const auto just_before = Sample({0, 0, std::nextafter(float(i), 0.0f), 0});
        assert(std::fabs(just_before.distance - at.distance) < 0.01f && std::fabs(just_before.y - at.y) < 0.01f);
        assert(std::abs(int(just_before.pitch) - int(at.pitch)) <= 3);
    }

    // スライドパッド: 遊びの中は動かない。向き 0 では上が奥（-z）、右が +x。1 を越える分は丸める。
    Pan pan{};
    MovePan(pan, 0.1f, 0.1f, 0, 1);
    assert(pan.x == 0 && pan.z == 0);
    MovePan(pan, 0, 1, 0, 1);
    assert(pan.x == 0 && pan.z == -6.0f);
    pan = {};
    MovePan(pan, 1, 0, 0, 1);
    assert(pan.x == 6.0f && pan.z == 0);
    pan = {};
    MovePan(pan, 0, 1, 1, 0); // 90 度
    assert(pan.x == -6.0f && pan.z == 0);
    pan = {};
    MovePan(pan, 1, 1, 0, 1);
    assert(std::fabs(std::hypot(pan.x, pan.z) - 6.0f) < 0.001f);
    std::puts("room camera: ok");
    return 0;
}
