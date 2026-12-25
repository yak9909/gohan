// 手紙のボタンの場所の切り替え: 循環・矢印の当たり・押して離す判定。
#include "game/pocket_trash_rules.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace gohan::game::pocket_trash;

int main() {
    // どちらの矢印でも替わり、続けて押すと戻る（循環）
    for (const Page page : {Page::Letter, Page::Trash})
        for (const int way : {-1, 1}) assert(Turned(page, way) != page && Turned(Turned(page, way), way) == page && Turned(Turned(page, way), -way) == page);

    // 当たり: 手紙のボタン（中心から ±32）には重ならない
    for (float x = -32; x <= 32; x += .5f) assert(HitArrow(x, 0) == 0);
    for (const int way : {-1, 1}) { // 矢印の絵の上は、全部当たる
        const float middle = ArrowShift + float(way) * ArrowDistance;
        for (float x = -7; x <= 7; ++x) assert(HitArrow(middle + x, 0) == way && HitArrow(middle + x, 17) == way && HitArrow(middle + x, -18) == 0);
        assert(HitArrow(middle + float(way) * 12, 0) == 0);
    }

    ArrowPress p;
    // 押して、同じ矢印で離すと決まる
    assert(p.Step(true, true, 1) == 0 && p.Pressed() == 1 && p.Holds());
    assert(p.Step(true, false, 0) == 1 && !p.Holds() && p.Pressed() == 0 && p.Step(true, false, 0) == 0);
    // 外へずらして離すと、何もしない。戻って離せば決まる
    p.Step(true, true, -1);
    assert(p.Step(true, true, 0) == 0 && p.Pressed() == 0 && p.Holds() && p.Step(true, false, 0) == 0);
    p.Step(true, true, -1); p.Step(true, true, 0); p.Step(true, true, -1);
    assert(p.Step(true, false, 0) == -1);
    // 反対の矢印で離しても決まらない
    p.Step(true, true, -1); p.Step(true, true, 1);
    assert(p.Step(true, false, 0) == 0);
    // 外から入って来た指（品を引いている指など）では押せない
    p.Step(true, true, 0);
    assert(p.Step(true, true, 1) == 0 && !p.Holds() && p.Step(true, false, 0) == 0);
    // 使えない間に触れた指は、使えるようになっても効かない。途中で使えなくなったら忘れる
    p.Step(false, true, 1);
    assert(p.Step(true, true, 1) == 0 && !p.Holds() && p.Step(true, false, 0) == 0);
    p.Step(true, true, 1); p.Step(false, true, 1);
    assert(!p.Holds() && p.Step(true, false, 0) == 0);
    std::puts("pocket trash: ok");
}
