// 内装の写しの検査・置き直す計画・保存と読み込みと交換の進み方・前の中身を失わない書き方。
#include "core/checked_write.hpp"
#include "core/files.hpp"
#include "game/room_interior_session.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
using namespace gohan::game::room_interior;
using namespace gohan::game::room_layout;

namespace {
// 品の番号で形を決める代役: 1 = 1×1、2 = 横 2 マスの台、3 = 壁掛け 1 マス、4 = 1×1 の台。
bool FakeShape(const Record &r, Shape &g) {
    if (r.item.id < 1 || r.item.id > 4) return false;
    g.wall = r.item.id == 3;
    g.supports = r.item.id == 2 || r.item.id == 4;
    g.count = r.item.id == 2 ? 2 : 1;
    for (unsigned i = 0; i < g.count; ++i) { g.x[i] = r.x + int(i); g.z[i] = r.z; }
    return true;
}
bool AnyWall(int, int, unsigned) { return true; }
constexpr Bounds Big{2, 2, 9, 9}, Small{2, 2, 5, 5};
Snapshot Make(const Bounds &bounds, std::vector<Record> records) {
    Snapshot s{};
    s.bounds = bounds;
    s.wallpaper = {100, 0};
    s.flooring = {200, 0};
    s.count = std::uint16_t(records.size());
    for (unsigned i = 0; i < records.size(); ++i) s.records[i] = records[i];
    Seal(s);
    return s;
}
Record Put(std::uint16_t id, int x, int z, int rotation = 0, int layer = 0) {
    return {{id, 0x123}, std::uint8_t(x), std::uint8_t(z), std::uint8_t(rotation), std::uint8_t(layer), 0};
}
bool PlanOf(const Snapshot &s, const Bounds &to, Plan &p) { return MakePlan(s, to, FakeShape, AnyWall, p); }

void TestLayout() {
    // 上の物・壁掛けを先に書いても、床 → 壁 → 上の順になる。
    const auto s = Make(Big, {Put(1, 6, 3, 0, 1), Put(3, 4, 1), Put(2, 6, 3), Put(1, 2, 2)});
    assert(Valid(s));
    Plan p;
    assert(PlanOf(s, Big, p) && p.count == 4 && !p.clipped);
    assert(p.order[0] == 2 && p.order[1] == 3 && p.order[2] == 1 && p.order[3] == 0);
    // 狭い部屋: 台が外なら上の物も置かない。壁掛けは同じ壁にあれば残る。
    assert(PlanOf(s, Small, p) && p.count == 2 && p.clipped == 2 && p.order[0] == 3 && p.order[1] == 1);
    // ゲームの今の部屋では壁でないマス: 同じ大きさなら黙って減らさず断る。
    assert(!MakePlan(s, Big, FakeShape, [](int, int, unsigned) { return false; }, p));
    assert(!PlanOf(Make(Big, {Put(1, 3, 3), Put(1, 3, 3)}), Big, p));          // 重なり
    assert(!PlanOf(Make(Big, {Put(1, 3, 3, 0, 1)}), Big, p));                  // 台が無い
    assert(!PlanOf(Make(Big, {Put(1, 3, 3), Put(1, 3, 3, 0, 1)}), Big, p));    // 載せられない物の上
    assert(!PlanOf(Make(Big, {Put(4, 3, 3), Put(2, 3, 3, 0, 1)}), Big, p));    // 台からはみ出す
    assert(!PlanOf(Make(Big, {Put(1, 10, 3)}), Big, p) && !PlanOf(Make(Big, {Put(3, 4, 2)}), Big, p));
    assert(!PlanOf(Make(Big, {Put(9, 3, 3)}), Big, p));                        // 知らない品
    assert(PlanOf(Make(Big, {}), Small, p) && !p.count && !p.clipped);

    // 1 ビットでも違えば読まない。
    for (unsigned i = 0; i < sizeof(s) * 8; ++i) {
        auto broken = s;
        reinterpret_cast<std::uint8_t *>(&broken)[i / 8] ^= std::uint8_t(1u << i % 8);
        assert(!Valid(broken));
    }
    const auto bad = [&](auto change) {
        auto t = s;
        change(t);
        t.checksum = Checksum(t);
        return !Valid(t);
    };
    assert(!bad([](Snapshot &) {}));
    assert(bad([](Snapshot &t) { t.count = 49; }) && bad([](Snapshot &t) { t.records[47].x = 1; }));
    assert(bad([](Snapshot &t) { t.records[0].item.flags |= 0x4000; }) && bad([](Snapshot &t) { t.bounds.max_x = 16; }));
}

struct FakeRoom {
    Bounds bounds = Big;
    Snapshot now = Make(Big, {Put(1, 2, 2), Put(1, 3, 3)});
    std::vector<Record> placed;
    unsigned leaving = 0, settle = 0, spawns = 0, fail_spawn = 0; // fail_spawn 回目の生成を断る
    bool here = true, idle = true, frozen = false, stuck = false, remove_ok = true;
    int resets = 0, finishes = 0, removes = 0;
    Snapshot finished{};

    bool Begin() { if (!idle) return false; frozen = true; return true; }
    bool Same() { return here; }
    void End() { frozen = false; }
    bool Capture(Snapshot &s) { s = now; return true; }
    bool CheckSurfaces(const Snapshot &s) { return s.wallpaper.id == 100; }
    bool SameSize(const Snapshot &s) { return s.bounds == bounds; }
    bool MakePlan(const Snapshot &s, Plan &p) { return PlanOf(s, bounds, p); }
    bool RemoveAll() {
        assert(frozen);
        ++removes;
        leaving = 2;
        return remove_ok;
    }
    bool Furniture(unsigned &count, bool ready) {
        if (!ready) { count = stuck ? 1 : leaving ? leaving-- : 0; if (!count) placed.clear(); return true; }
        count = unsigned(placed.size());
        return settle ? (--settle, false) : true;
    }
    void ResetChips() { ++resets; }
    bool Spawn(const Record &r) {
        if (++spawns == fail_spawn) return false;
        placed.push_back(r);
        settle = 3;
        return true;
    }
    void Finish(const Snapshot &s) { ++finishes; finished = s; }
};
struct Run {
    FakeRoom room;
    Session<FakeRoom> session{room};
    std::vector<Ask> asks;
    // 頼みに答えながら終わりまで進める。answers は頼みの順の答え（足りない分は「はい」）。
    End Go(std::vector<bool> answers = {}, unsigned limit = 20000) {
        for (unsigned i = 0; i < limit; ++i) {
            if (const auto end = session.Step(); end != End::None) { assert(!session.Busy() && !room.frozen); return end; }
            const auto ask = session.TakeAsk();
            if (ask == Ask::None) continue;
            assert(session.TakeAsk() == Ask::None);
            session.Answer(asks.size() < answers.size() ? answers[asks.size()] : true);
            asks.push_back(ask);
        }
        return End::None;
    }
};
void TestSession() {
    const auto same = Make(Big, {Put(1, 5, 5), Put(4, 6, 6), Put(1, 6, 6, 0, 1)});
    const auto wide = Make({2, 2, 12, 12}, {Put(1, 5, 5), Put(1, 12, 12)});
    { // 保存は部屋を変えず、書いている間は画面を止めない。
        Run r;
        assert(!r.session.Start(Kind::Load, nullptr) && r.session.Start(Kind::Save, nullptr) && !r.session.Start(Kind::Save, nullptr));
        assert(r.session.Step() == End::None && !r.room.frozen && r.session.TakeAsk() == Ask::Save);
        r.room.here = false;
        r.session.Answer(true);
        assert(r.session.Step() == End::Saved && !r.room.removes);
    }
    { Run r; r.session.Start(Kind::Save, nullptr); assert(r.Go({false}) == End::SaveFailed); }
    { Run r; r.room.idle = false; r.session.Start(Kind::Load, &same); assert(r.Go() == End::NotReady && r.asks.empty()); }
    { // 読み込み: 退避してから変える。
        Run r;
        r.session.Start(Kind::Load, &same);
        assert(r.Go() == End::Loaded && r.asks == std::vector<Ask>{Ask::Backup});
        assert(r.room.placed.size() == 3 && r.room.placed[2].layer == 1 && r.room.resets == 1 && r.room.finishes == 1);
        assert(std::memcmp(&r.session.Before(), &r.room.now, sizeof(Snapshot)) == 0);
    }
    { Run r; r.session.Start(Kind::Load, &same); assert(r.Go({false}) == End::BackupFailed && !r.room.removes); }
    { // 大きさが違えば聞く。断れば何も変えない。
        Run r;
        r.session.Start(Kind::Load, &wide);
        assert(r.Go({false}) == End::Cancelled && r.session.Clipped() == 1 && !r.room.removes);
        r.asks.clear();
        r.session.Start(Kind::Load, &wide);
        assert(r.Go() == End::Loaded && r.asks == (std::vector<Ask>{Ask::Confirm, Ask::Backup}) && r.room.placed.size() == 1);
    }
    { auto paper = same; paper.wallpaper.id = 7; Seal(paper); Run r; r.session.Start(Kind::Load, &paper); assert(r.Go() == End::Invalid); }
    { // 交換: 反映が済んでから枠へ戻す。書けなければ部屋も戻す。
        Run r;
        r.session.Start(Kind::Swap, &same);
        assert(r.Go() == End::Swapped && r.asks == (std::vector<Ask>{Ask::Backup, Ask::Exchange}) && r.room.finishes == 1);
        Run f;
        f.session.Start(Kind::Swap, &same);
        assert(f.Go({true, false}) == End::Restored && f.room.finishes == 2 && f.room.placed.size() == 2);
        assert(std::memcmp(&f.room.finished, &f.room.now, sizeof(Snapshot)) == 0);
    }
    { // 生成の失敗 → 元へ戻す。戻すのも失敗 → そう伝える。
        Run r;
        r.room.fail_spawn = 2;
        r.session.Start(Kind::Load, &same);
        assert(r.Go() == End::Restored && r.room.placed.size() == 2 && r.room.removes == 2);
        Run f;
        f.room.remove_ok = false;
        f.session.Start(Kind::Load, &same);
        assert(f.Go() == End::RestoreFailed);
    }
    { Run r; r.room.stuck = true; r.session.Start(Kind::Load, &same); assert(r.Go() == End::RestoreFailed); } // 時間切れ 2 回
    { // 待っている間に部屋が変わった。遅れて来た答えは捨てる。
        Run r;
        r.session.Start(Kind::Load, &same);
        assert(r.session.Step() == End::None && r.session.TakeAsk() == Ask::Backup && r.room.frozen);
        r.room.here = false;
        assert(r.session.Step() == End::RoomChanged && !r.room.frozen && !r.room.removes);
        r.session.Answer(true);
        assert(r.session.Step() == End::None && !r.session.Busy());
        r.room.here = true;
        r.session.Start(Kind::Load, &same);
        assert(r.session.Step() == End::None && r.session.Step() == End::None && !r.room.removes);
        r.session.Abort();
        assert(!r.session.Busy() && !r.room.frozen);
    }
}

// n 回目の操作を失敗させる。
struct FakeDisk {
    std::map<std::string, std::vector<std::uint8_t>> files;
    int calls = 0, fail = 0;
    bool Fail() { return ++calls == fail; }
    bool Exists(const char *p) { return files.count(p) != 0; }
    bool Rename(const char *a, const char *b) {
        if (Fail() || !files.count(a) || files.count(b)) return false;
        files[b] = files[a];
        files.erase(a);
        return true;
    }
    bool Remove(const char *p) { return !Fail() && files.erase(p); }
    bool Write(const char *p, std::span<const std::uint8_t> d) {
        const bool bad = Fail();
        files[p].assign(d.begin(), d.end() - bad); // 途中まで書いて失敗
        return !bad;
    }
    bool Same(const char *p, std::span<const std::uint8_t> d) {
        return !Fail() && files.count(p) && files[p] == std::vector<std::uint8_t>(d.begin(), d.end());
    }
};
void TestWrite() {
    using gohan::core::files::CheckedWrite;
    const std::vector<std::uint8_t> before{1, 2, 3}, after{4, 5, 6, 7};
    for (int had = 0; had < 2; ++had)
        for (int fail = 0; fail < 12; ++fail) {
            FakeDisk disk;
            if (had) disk.files["a"] = disk.files["a.old"] = before;
            disk.fail = fail;
            const bool ok = CheckedWrite("a", after, disk);
            assert(fail || ok);
            if (ok) assert(disk.files["a"] == after);
            else if (had) assert((disk.Exists("a") && disk.files["a"] == before) || disk.files["a.old"] == before);
            else assert(!disk.Exists("a"));
            // 次の回は、どこで止まっていても書ける。
            disk.fail = 0;
            assert(CheckedWrite("a", before, disk) && disk.files["a"] == before);
        }
    { // 名前を替える途中で止まった物は、読む前に戻る。
        using gohan::core::files::RecoverPrevious;
        FakeDisk disk;
        disk.files["a.old"] = before;
        disk.files["a.tmp"] = after;
        assert(RecoverPrevious("a", disk) && disk.files["a"] == before && !disk.Exists("a.old"));
        disk.files["a.old"] = after; // 両方あれば今の物を使う
        assert(RecoverPrevious("a", disk) && disk.files["a"] == before && RecoverPrevious("b", disk));
    }
    // 本物のファイルでも。
    const std::string path = "build/host/checked_write.bin";
    std::remove(path.c_str());
    assert(gohan::core::files::WriteChecked(path.c_str(), before) && gohan::core::files::WriteChecked(path.c_str(), after));
    std::remove((path + ".old").c_str());
    assert(std::rename(path.c_str(), (path + ".old").c_str()) == 0);
    const auto read = gohan::core::files::ReadChecked(path.c_str(), 16);
    assert(read.size == 4 && read.data[3] == 7);
}
} // namespace

int main() {
    TestLayout();
    TestSession();
    TestWrite();
    std::puts("room_interior: ok");
}
