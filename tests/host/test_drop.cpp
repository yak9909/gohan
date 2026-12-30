// ドロップ方法・ドロップアニメの、知らせの中身と進め方。
#include "game/drop_rules.hpp"
#include <cassert>
#include <cstdio>
#include <string>
using namespace gohan::game::drop;

namespace {
std::string log;
unsigned left = 32, free_emitters = 128;
std::uint8_t state = StateIdle;
bool pending = false, pockets = false, shared = false, start_ok = true, busy = false, busy_own = false, tree_ok = true;
Cell confirmed{}, told{}, animated{};
const Port port{
    [] { return Budget{free_emitters, 512, 550, 0x96000, 20}; }, [] { return left; }, [](Job &job) { job.tree = {10, 30}; return tree_ok; }, [](Cell cell) { return busy || (busy_own && cell.x == 10); }, [](const Job &) { log += 'B'; return true; }, [](Cell cell) { log += 'C'; confirmed = cell; },
    [](Anim anim, const Job &job) { if (!start_ok) return false; animated = job.Target(); log += 'A'; state = StateOf(anim); pending = true; return true; },
    [](Cell cell) { log += 'T'; told = cell; }, [](const Job &) { log += 'P'; }, [] { return state; }, [] { return pending; },
    [] { log += 'I'; state = StateIdle; }, [] { return pockets; }, [] { log += 'M'; state = StatePockets; }, [] { return Cell{10, 30}; }, [] { log += 'D'; }, [] { return shared; }};
void Reset() { log.clear(); left = 32; free_emitters = 128; state = StateIdle; pending = pockets = shared = busy = busy_own = false; start_ok = tree_ok = true; }
Job Make(Method method, Anim anim, int x = 20) { return {{x, 30}, {0x2001, 0}, method, anim, 0}; }
void Steps(Runner &r, unsigned n) { while (n--) r.Step(0); }
} // namespace

int main() {
    // 指定なしは既存の旗を保ち、明示0は旗だけを消す。埋没印は ID ではなく上位半語。
    constexpr ItemWord original{0x2001, 0x2345};
    static_assert(ApplyFlags(original, NoFlags).flags == 0x2345);
    constexpr ItemWord tagged{0xA001, 0x2345};
    static_assert(ApplyFlags(tagged, NoFlags).id == 0xA001 && ApplyFlags(tagged, NoFlags).flags == 0x2345);
    static_assert(ApplyFlags(tagged, 0).id == 0xA001 && ApplyFlags(tagged, 0).flags == 0);
    static_assert(ApplyFlags(tagged, 0x8000).id == 0xA001 && ApplyFlags(tagged, 0x8000).flags == 0x8000);
    // 変換済みの品（植えた花・火花の番号）にも同じ指定。ただし局所呼出以外は変更しない。
    constexpr ItemWord converted{0x33A0, 0};
    static_assert(ApplyFlags(converted, NoFlags).flags == 0 && ApplyFlags(converted, 0x8000).id == 0x33A0);
    static_assert(OverrideRequest(true, false, true, 0x0A, 0));
    static_assert(OverrideRequest(true, false, true, 0x0C, 0x8000));
    static_assert(OverrideRequest(true, false, true, 0x10, 0xFFFF));
    static_assert(!OverrideRequest(true, false, true, 0x0A, NoFlags));
    static_assert(!OverrideRequest(true, false, false, 0x0C, 0x8000));
    static_assert(!OverrideRequest(true, true, true, 0x0A, 0x8000));
    static_assert(!OverrideRequest(false, false, true, 0x0A, 0x8000));
    static_assert(!OverrideRequest(true, false, true, 0x0B, 0x8000));
    static_assert(ApplyFlags(original, 0).id == original.id && ApplyFlags(original, 0).flags == 0);
    static_assert(ApplyFlags(original, 0x8000).flags == 0x8000);
    static_assert(ApplyFlags(original, 0xFFFF).flags == 0xFFFF);
    static_assert(ApplyFlags(original, -1).flags == original.flags);
    static_assert(ApplyFlags({}, 0x8000).flags == 0);
    static_assert(ItemValue(0x2001, 0x8000) == 0x80002001u);
    static_assert(ItemValue(0x2001, NoFlags) == 0x2001u && ItemValue(0x2001, 0) == 0x2001u);
    static_assert(ItemFlags(0x80002001u) == 0x8000 && ItemFlags(0x0000A001u) == 0);
    static_assert(ItemValue(0x7FFE, 0x8000) == 0x7FFE);
    const auto buried = MakeNotice(Method::Bury, {}, ApplyFlags(original, 0x8000), original, 0, 0, 0, {20, 30});
    assert(buried.to.id == original.id && buried.to.flags == 0x8000 && buried.show.flags == original.flags);
    // ホストの返事を待たない種別。「拾う」の仲間（拾い終わるまで鍵を残す物）と木は入らない。
    for (const int kind : {0x07, 0x0A, 0x0B, 0x0C, 0x0D, 0x13, 0x1C}) assert(GrantsAlone(kind));
    for (const int kind : {2, 4, 5, 21, 23, 24, 25, 26, 8, 9, 14, 15, 0x10, 0x22, 0, -1}) assert(!GrantsAlone(kind));
    const auto lock = MakeLockNotice(6, 0x21, {20, 30});
    assert(lock.from.id == 0x7FFE && lock.to.id == 0x7FFE && lock.show.id == 0x7FFE && lock.kind_player == 2 && lock.stage == 0x20 && lock.room == 0x21 && lock.x == 20 && lock.y == 30 && !lock.flags);
    static_assert(StageSpread == 0x1C && (StageMask & StageSpread) == StageSpread && (StageMask & StageLock) == StageLock);
    // 知らせの中身: 確定させる印と、余分な処理を起こさない品。
    StatePacket packet{};
    packet.room = 3; packet.serial = 9;
    const AnimData data{{20, 30}, 0x12, 100, -200, {0x334D, 0}};
    const std::int16_t at[2] = {100, -200};
    FillState(packet, Anim::Pick, data);
    assert(packet.state == 0x3D && packet.room == 3 && packet.serial == 9);
    assert(packet.args[0] == 0xFE && packet.args[1] == 0x7F && packet.args[4] == 20 && packet.args[5] == 30 && packet.args[7] == 0x12 && !std::memcmp(packet.args + 9, at, 4));
    FillState(packet, Anim::ScoopHit, data);
    assert(packet.state == 0x4C && packet.args[0] == 20 && packet.args[1] == 30 && packet.args[3] == 1 && !std::memcmp(packet.args + 4, at, 4));
    FillState(packet, Anim::AxeBounce, data);
    assert(packet.state == 0x58 && packet.args[2] == 0xFE && (packet.args[14] & 8) && !(packet.args[14] & 6) && !std::memcmp(packet.args + 6, at, 4));
    FillState(packet, Anim::AxeHit, data);
    assert(packet.state == 0x5A && packet.args[2] == 0x4D && packet.args[3] == 0x33 && !packet.args[6] && !packet.args[7]);
    for (unsigned i = unsigned(Anim::Pick); i < unsigned(Anim::Count); ++i) assert(CanStart(StateOf(Anim(i))));
    assert(CanStart(StateIdle) && CanStart(StatePockets) && !CanStart(0) && !CanStart(0x10) && !CanStart(0x80));

    const auto notice = MakeNotice(Method::Chop, {Tree, 0}, {0x2001, 0}, {0x2001, 0}, FlagFelled, 2, 5, {20, 30});
    std::uint8_t raw[22];
    std::memcpy(raw, &notice, sizeof(raw));
    assert(raw[0] == 0x26 && raw[4] == 0x01 && raw[5] == 0x20 && raw[12] == (0x0E << 2 | 2) && raw[13] == 0x0C && raw[14] == 0x20 && raw[18] == 5 && raw[19] == 20 && raw[20] == 30);

    static Runner r(port);
    auto flagged = Make(Method::Fall, Anim::None);
    flagged.item = ApplyFlags(flagged.item, 0x8000);
    flagged.explicit_flags = true;
    assert(r.Add(flagged));
    flagged.item.flags = 0; // 呼び出し側が値を変えても、列に預けた品の旗は変わらない。
    ItemWord queued{};
    assert(r.Planned(flagged.cell, queued) && queued.id == 0x2001 && queued.flags == 0x8000);
    r.Forget(flagged.cell);
    assert(!r.Planned(flagged.cell, queued));
    // アニメなし: 自分で終わる物は作るだけ、ほかは続けて確定させる。通信中は相手の側も。
    assert(r.Now(Make(Method::Fall, Anim::None)) && log == "B"); Reset();
    assert(r.Now(Make(Method::Bury, Anim::Match)) && log == "B"); Reset();
    assert(r.Now(Make(Method::Rock, Anim::None)) && log == "BC"); Reset();
    shared = true;
    assert(r.Now(Make(Method::Rock, Anim::None)) && log == "BCT"); Reset();
    shared = true;
    assert(r.Now(Make(Method::Fall, Anim::None)) && log == "B"); Reset();
    // 空を置く時: 置く物の絵を作る種別は、相手に知らせない。
    assert(IsEmpty({}) && IsEmpty({0xFFFE, 0}) && !IsEmpty({0x2001, 0}));
    for (const auto method : {Method::Game, Method::Fall, Method::Bury, Method::Plant, Method::Paste, Method::Rock, Method::FromTree}) assert(ShowsItem(method));
    for (const auto method : {Method::Pick, Method::Foot, Method::Dig, Method::Chop, Method::Shake}) assert(!ShowsItem(method));
    left = Runner::Spare; assert(!r.Now(Make(Method::Rock, Anim::None)) && log.empty()); Reset();
    busy = true; assert(!r.Now(Make(Method::Rock, Anim::None)) && log.empty()); Reset();

    // アニメあり: 記録を先に作り、確定はアニメに任せる。途中で続けて置くと、同じアニメを始めから。
    assert(r.Now(Make(Method::Rock, Anim::Match)) && log == "BA" && state == 0x58 && r.Animating());
    assert(r.Now(Make(Method::Rock, Anim::Match, 21)) && log == "BABA");
    Steps(r, 10); pending = false; Steps(r, 10); assert(log == "BABA" && r.Animating());
    state = StateIdle; Steps(r, 1); assert(log == "BABA" && !r.Animating()); Reset();
    // 預かっている品は、次のアニメを始めた後に置く（前のアニメの確定に消されない）。
    assert(r.Now(Make(Method::Fall, Anim::ScoopDig)) && r.Now(Make(Method::Fall, Anim::ScoopDig, 21)) && log == "AAB");
    ItemWord held;
    assert(!r.Planned({20, 30}, held) && r.Planned({21, 30}, held));
    pending = false; Steps(r, Runner::AfterConfirm); assert(log == "AABB"); state = StateIdle; Steps(r, 1); Reset();
    // 持ち物の画面から続けて落としても、最後のアニメの後に 1 回だけ戻す。
    state = StatePockets; pockets = true;
    assert(r.Now(Make(Method::Rock, Anim::Match)) && r.Now(Make(Method::Rock, Anim::Match, 21)));
    pending = false; state = StateIdle; Steps(r, 3); assert(log == "BABAM"); Reset();
    // アニメを始められない時・始めてはいけない状態の時は、自分で確定させる。
    start_ok = false; assert(r.Now(Make(Method::Dig, Anim::Match)) && log == "BC" && !r.Animating()); Reset();
    state = 0x10; assert(r.Now(Make(Method::Dig, Anim::Match)) && log == "BC"); Reset();

    // 自分で終わる演出は、アニメの確定が過ぎてから。
    assert(r.Now(Make(Method::Fall, Anim::ScoopDig)) && log == "A");
    ItemWord item;
    assert(r.Planned({20, 30}, item) && item.id == 0x2001 && !r.Planned({21, 30}, item));
    Steps(r, 20); assert(log == "A");
    pending = false; Steps(r, Runner::AfterConfirm - 1); assert(log == "A");
    Steps(r, 1); assert(log == "AB" && !r.Planned({20, 30}, item));
    state = StateIdle; Steps(r, 1); assert(!r.Animating()); Reset();
    // 穴から出るアニメは、置くマスを自分で確定させ、粒の後に、自分のいるマスから切り離す。
    assert(r.Now(Make(Method::Fall, Anim::Escape)) && log == "AB"); pending = false; Steps(r, 60); assert(log == "ABD");
    state = StateIdle; Steps(r, 1); assert(log == "ABD" && !r.Animating()); Reset();
    assert(r.Now(Make(Method::Rock, Anim::Escape)) && r.Now(Make(Method::Rock, Anim::Escape, 21)) && log == "BACBAC");
    state = StateIdle; Steps(r, 1); Reset();
    // 通信中: 相手の側はこのアニメを抜ける時に自分のいるマスを確定させるので、そこは知らせず、アニメの間は置かない。
    shared = true;
    assert(r.Now(Make(Method::Rock, Anim::Escape)) && log == "BACT" && !r.Now(Make(Method::Rock, Anim::Escape, 10)) && r.Taken({10, 30}));
    busy_own = true; log.clear(); assert(r.Now(Make(Method::Rock, Anim::Escape, 22)) && log == "BCT"); // やり直さない
    state = StateIdle; Steps(r, 1); assert(!r.Taken({10, 30})); Reset();
    shared = true; assert(r.Now(Make(Method::Rock, Anim::Escape, 10)) && log == "BAC"); state = StateIdle; Steps(r, 1); Reset();
    // 掘り出すアニメは、しまう動きの前に終わらせる。
    assert(r.Now(Make(Method::Rock, Anim::ScoopGet)) && log == "BA"); pending = false;
    Steps(r, Runner::ShowTime); assert(log == "BAI"); Steps(r, 1); assert(!r.Animating()); Reset();

    // 持ち物の画面が開いたままなら戻す。閉じていたら戻さない。
    state = StatePockets; pockets = true;
    assert(r.Now(Make(Method::Rock, Anim::Match))); pending = false; state = StateIdle; Steps(r, 1); assert(log == "BAM" && state == StatePockets); Reset();
    state = StatePockets; pockets = true;
    assert(r.Now(Make(Method::Rock, Anim::Match))); pending = pockets = false; state = StateIdle; Steps(r, 1); assert(log == "BA"); Reset();

    // 道具を持っていて、別の状態を挟んでから立った状態になっても戻す。いつまでも待たない。
    state = StatePockets; pockets = true;
    assert(r.Now(Make(Method::Rock, Anim::Match))); pending = false; state = 0x38; Steps(r, 5); assert(log == "BA" && !r.Animating());
    state = StateIdle; Steps(r, 1); assert(log == "BAM"); Steps(r, 5); assert(log == "BAM"); Reset();
    state = StatePockets; pockets = true;
    assert(r.Now(Make(Method::Rock, Anim::Match))); pending = false; state = 0x38; Steps(r, Runner::BackLimit + 2); state = StateIdle; Steps(r, 2); assert(log == "BA"); Reset();
    // アニメの後に置く品があるマスは、次の品に使わせない。
    assert(r.Now(Make(Method::Fall, Anim::ScoopDig)) && !r.Now(Make(Method::Rock, Anim::None)) && log == "A");
    pending = false; Steps(r, Runner::AfterConfirm); assert(log == "AB"); state = StateIdle; Steps(r, 1); Reset();
    // 村の外では、品を預からない。
    auto island = Make(Method::Fall, Anim::ScoopDig); island.room = 104;
    assert(r.Now(island) && log == "B"); Reset();
    // 木を切るのは、打数の表がある村の内側だけ。
    assert(Allowed(Method::Chop, {16, 16}) && Allowed(Method::Chop, {95, 79}) && !Allowed(Method::Chop, {15, 40}) && !Allowed(Method::Chop, {96, 40}));
    assert(!Allowed(Method::Chop, {40, 10}) && !Allowed(Method::Chop, {40, 90}) && Allowed(Method::Shake, {5, 5}));

    // 木から落とす: 確定させるのは、置くマスでなく木のマス。落ちる先は 3 マスまで。
    assert(FallTo({20, 30}, {21, 29}) == (5 | 3 << 4) && FallTo({20, 30}, {17, 33}) == (1 | 7 << 4) && !FallTo({20, 30}, {20, 30}) && !FallTo({20, 30}, {24, 30}));
    assert(WithinReach({20, 30}, {20, 30}) && WithinReach({20, 30}, {23, 27}) && !WithinReach({20, 30}, {24, 30}));
    // 木を出す所: これから置くマスを一番避け、次に足元の 3×3、その次に空きのマス。
    assert(TreeCost(false, false, false) < TreeCost(false, false, true) && TreeCost(false, false, true) < TreeCost(false, true, false));
    assert(TreeCost(false, true, true) < TreeCost(true, false, false));
    shared = true;
    assert(r.Now(Make(Method::FromTree, Anim::None)) && log == "BCT" && confirmed.x == 10 && told.x == 10); Reset();
    assert(r.Now(Make(Method::FromTree, Anim::Match)) && log == "BA" && state == 0x6B && animated.x == 10);
    pending = false; state = StateIdle; Steps(r, 1); Reset();
    tree_ok = false; assert(!r.Now(Make(Method::FromTree, Anim::None)) && log.empty());
    assert(r.Add(Make(Method::FromTree, Anim::None)) && r.Add(Make(Method::FromTree, Anim::None, 21)));
    Steps(r, Runner::StuckLimit); assert(log.empty()); Steps(r, 1); assert(log == "P"); tree_ok = true; Steps(r, 1); assert(log == "PBC"); Reset();
    const auto tree = MakeTreeNotice({0x2001, 0}, {0x2100, 0}, FlagDropsItem, 0x35, 1, 0, {10, 30});
    std::memcpy(raw, &tree, sizeof(raw));
    assert(raw[0] == 0x71 && raw[5] == 0x20 && raw[9] == 0x21 && raw[12] == (0x09 << 2 | 1) && raw[14] == 8 && raw[15] == 0x35 && raw[19] == 10);

    // 列: 1 コマの数、取り消し、場所を移った時、ふさがったマス。
    for (int i = 0; i < 10; ++i) assert(r.Add(Make(Method::Rock, Anim::None, 20 + i)));
    r.Forget({25, 30}); assert(!r.Planned({25, 30}, item) && r.Planned({29, 30}, item));
    Steps(r, 1); assert(log == "BCBCBCBC"); log.clear();
    left = Runner::Spare; Steps(r, 3); assert(log.empty()); left = 32;
    free_emitters = 63; Steps(r, Runner::StuckLimit - 10); assert(log.empty() && r.Waiting() == 5); free_emitters = 128; // 粒が消えるのを待つ
    assert(Enough({64, 256, 100, 0x32000, 6}) && !Enough({64, 255, 100, 0x32000, 6}) && !Enough({64, 256, 99, 0x32000, 6}));
    assert(!Enough({64, 256, 100, 0x31FFF, 6}) && !Enough({64, 256, 100, 0x32000, 5}) && !Enough({}));
    r.Step(-1); assert(log.empty());
    shared = true; Steps(r, 1); assert(log == "BCTBCT"); log.clear(); shared = false;
    // 使っているマスは後へ回し、ほかを先に行う。直には置かない。空いたら行う。
    r.Flush(); log.clear();
    assert(r.Add(Make(Method::Rock, Anim::None, 10)) && r.Add(Make(Method::Rock, Anim::None, 21)) && r.Add(Make(Method::Rock, Anim::None, 22)));
    busy_own = true; Steps(r, 1); assert(log == "BCBC" && r.Waiting() == 1 && r.Planned({10, 30}, item));
    Steps(r, 200); assert(log == "BCBC" && r.Waiting() == 1);
    busy_own = false; Steps(r, 1); assert(log == "BCBCBC" && !r.Waiting()); Reset();
    for (int i = 0; i < 3; ++i) assert(r.Add(Make(Method::Rock, Anim::None, 20 + i)));
    r.Step(7); assert(log == "PPP"); Reset();
    assert(r.Now(Make(Method::Fall, Anim::ScoopDig))); r.Step(7); assert(log == "AP" && !r.Animating()); Reset();
    for (unsigned i = 0; i < Runner::Queue; ++i) assert(r.Add(Make(Method::Rock, Anim::None)));
    assert(!r.Add(Make(Method::Rock, Anim::None)));
    r.Flush(); assert(log.size() == Runner::Queue && !r.Planned({20, 30}, item));
    std::puts("drop: ok");
}
