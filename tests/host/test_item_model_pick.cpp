// モデルの割り当ての表と、上画面に出す見本の収め方。
#include "features/item_model/assignments.hpp"
#include "game/model_preview.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace gohan;
using features::item_model::Assignments;
namespace {
void TestAssignments() {
    Assignments a;
    assert(a.Set(0x3359, "星のスコップ.bcres") && a.Set(0x28F6, "gas mask.BCRES"));
    assert(a.Text() == "3359 星のスコップ.bcres\n28F6 gas mask.BCRES\n");
    assert(Assignments::Parse(a.Text()).All() == a.All());
    assert(a.Set(0x3359, "b.bcres") && a.All().size() == 2 && *a.Find(0x3359) == "b.bcres"); // 入れ替え
    assert(a.Remove(0x3359) && !a.Remove(0x3359) && !a.Find(0x3359));
    // 使えない番号と名前は、表を変えない
    for (const long id : {-1L, 0x1FFFL, 0x372BL, 0x7FFFL, 0xFFFFL}) assert(!Assignments::ValidId(id));
    assert(Assignments::ValidId(0x2000) && Assignments::ValidId(0x372A));
    for (const char *name : {"", ".bcres", "a.txt", "../a.bcres", "a\\b.bcres", "sd:a.bcres", "a\nb.bcres"}) assert(!Assignments::ValidFile(name) && !a.Set(0x3000, name));
    assert(!Assignments::ValidFile(std::string(Assignments::MaxName, 'a') + ".bcres"));
    assert(a.All().size() == 1);
    // フォルダは 1 つ下まで
    assert(a.Set(0x3359, "scoop/星 1.bcres") && Assignments::Parse(a.Text()).All() == a.All());
    for (const char *name : {"/a.bcres", "a/b/c.bcres", "./a.bcres", "scoop/", "scoop/.bcres", "scoop/a.txt", "..\\a.bcres"}) assert(!Assignments::ValidFile(name));
}
void TestChoices() {
    const auto c = Assignments::Choices("scoop", {"b.bcres", "a.bcres", "memo.txt"}, {"z.bcres", "c.BCRES", "x.png"}, 99);
    assert((c == std::vector<std::string>{"scoop/a.bcres", "scoop/b.bcres", "c.BCRES", "z.bcres"}));
    assert(Assignments::Shown(c[0]) == "a" && Assignments::Shown(c[3]) == "z");
    assert(Assignments::Choices("scoop", {"b.bcres"}, {"z.bcres"}, 1).size() == 1);
    assert((Assignments::Choices("", {}, {"z.bcres"}, 9) == std::vector<std::string>{"z.bcres"}));
}
void TestParse() {
    // 壊れた行は飛ばし、残りを読む。同じ番号は後の行。
    const auto a = Assignments::Parse("zzzz a.bcres\r\n3359 a.bcres\r\n33 b.bcres\n3359  \n\n28f6 c.bcres\n3359 d.bcres\nFFFF e.bcres\n28F6");
    assert(a.All().size() == 2 && *a.Find(0x3359) == "d.bcres" && *a.Find(0x28F6) == "c.bcres");
    assert(Assignments::Parse("").All().empty());
    Assignments full;
    for (unsigned i = 0; i < Assignments::Max; ++i) assert(full.Set(std::uint16_t(0x3000 + i), "a.bcres"));
    assert(!full.Set(0x3100, "a.bcres") && full.Set(0x3000, "b.bcres")); // 満杯でも、入れ替えはできる
}
void TestTurn() {
    using namespace game::model_preview;
    const Bounds bounds{{3, -2, 5}, 10};
    const auto apply = [](const std::array<float, 12> &m, float x, float y, float z) {
        std::array<float, 3> out;
        for (unsigned r = 0; r < 3; ++r) out[r] = m[4 * r] * x + m[4 * r + 1] * y + m[4 * r + 2] * z + m[4 * r + 3];
        return out;
    };
    for (unsigned angle = 0; angle < 65536; angle += 4096) {
        const auto m = Turn(bounds, std::uint16_t(angle));
        for (const float v : apply(m, 3, -2, 5)) assert(std::fabs(v) < 1e-3f); // 中心は原点へ
        for (const auto &p : {apply(m, 13, -2, 5), apply(m, 3, 8, 5), apply(m, 3, -2, -5)})
            assert(std::fabs(std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]) - 30) < 1e-2f); // 端はいつも同じ距離
        assert(apply(m, 3, 8, 5)[1] > 29); // 上は上のまま
    }
    // 1/4 回すと、+Z が +X へ来る（ゲームの Y 軸の回転と同じ向き）
    const auto p = apply(Turn({{}, 30}, 16384), 0, 0, 30);
    assert(std::fabs(p[0] - 30) < 1e-2f && std::fabs(p[2]) < 1e-2f);
}
void TestMeasure() {
    using namespace game::model_preview;
    const std::uint8_t nothing[64]{};
    const auto b = Measure(nothing, sizeof(nothing));
    assert(b.radius == 20 && b.centre[0] == 0); // 読めない物でも、割り算が壊れない
}
} // namespace
int main() {
    TestAssignments();
    TestChoices();
    TestParse();
    TestTurn();
    TestMeasure();
    std::puts("item_model_pick OK");
}
