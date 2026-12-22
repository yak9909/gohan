// 公共事業のプレビュー: 大きさの先読みと、種類の切り替えのフレーム数。ゲーム側だけを代役にする。
#include "world/preview.hpp"
#include "core/frame.hpp"
#include "core/jobs.hpp"
#include "game/building_preview.hpp"
#include "game/scene_native.hpp"
#include "world/fgobj_draw_hook.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace gohan;
namespace pv = game::preview;
namespace {
int scene_a, scene_b;
unsigned look = 0;                   // 役場（番号 0x50）の見た目
std::vector<std::string> resolved;   // 大きさを引いた順
unsigned creates = 0, destroys = 0, submits = 0, load_calls = 0;
bool in_flight = false, stuck = false;
std::string shown_model;
void Frame() { core::jobs::Global().Deliver(); core::frame::Global().Dispatch(); }
void Work() { while (core::jobs::Global().WorkOne()) {} }
void FrameWork() { Frame(); Work(); }
void Nothing(void *) {}
} // namespace
namespace gohan::game::preview {
bool ModelName(std::uint16_t id, char (&out)[48]) {
    if (id == 0x50) std::snprintf(out, sizeof(out), "sobj_officeA%02u", look);
    else std::snprintf(out, sizeof(out), "%s%03u", id == 200 ? "none_" : "fobj_", unsigned(id));
    return id != 200;
}
void Paths(const char *model, Source &s) {
    std::snprintf(s.model, sizeof(s.model), "%s", model);
    for (unsigned i = 0; i < Files; ++i) std::snprintf(s.paths[i], sizeof(s.paths[i]), "%s/%u", model, i);
}
void ResolveSizes(Source &s) {
    resolved.push_back(s.model);
    for (auto &n : s.sizes) n = 1000;
    s.ok = std::string(s.model) != "fobj_201";
}
void MakeTranslucent(const std::uintptr_t *, unsigned, std::uint8_t, Translucent &) {}
void SetAlpha(const Translucent &, std::uint8_t) {}
bool Pose(std::uint16_t, unsigned, unsigned, std::array<float, 12> &) { return true; }
} // namespace gohan::game::preview
namespace gohan::game::scene {
struct Native::State { Plan plan; };
Identity Native::Current() { return {&scene_a, &scene_b, 0}; }
heap::Room Native::Room() { return {1000000, 1000000, true}; }
bool Native::Create(const Plan &p, std::uint32_t) { assert(!state_ && creates == destroys); state_ = new State{p}; ++creates; return true; }
// 頼んだ次のフレームで読み終わる。
int Native::Load(std::size_t) { ++load_calls; if (stuck || !in_flight) { in_flight = true; return 0; } in_flight = false; return 1; }
bool Native::Setup(std::size_t) { return true; }
bool Native::Find(const Plan &p) { assert(p.files[0].bytes == 1000 && p.files[0].path == p.model + "/0"); shown_model = p.model; return true; }
bool Native::Build() { return true; }
void Native::Destroy() { if (!state_) return; assert(!in_flight); delete state_; state_ = nullptr; ++destroys; }
void Native::Wait() {}
bool Native::Prepare(std::uintptr_t, const instance::Matrix &) { return true; }
void Native::ResetMatrixCache(std::uintptr_t) {}
void Native::Meshes(std::uintptr_t) {}
unsigned Native::Materials(std::uintptr_t *, unsigned) { return 0; }
bool Native::Submit(const instance::Matrix &) { ++submits; return true; }
} // namespace gohan::game::scene
namespace gohan::world { bool FgobjDrawHook::Available() { return true; } }

int main() {
    namespace P = world::Preview;
    assert(P::Feature().Wire());
    int owner;
    std::vector<std::uint16_t> ids;
    for (std::uint16_t id = 0; id < 175; ++id) ids.push_back(id);
    ids.push_back(200); // プレビューの無い種類は飛ばす

    // 作業の列が満杯で頼めなくても、空けば続ける。ほかの仕事が並んでいる間は譲る。
    for (unsigned i = 0; i < core::limits::Jobs; ++i) assert(core::jobs::Submit({nullptr, Nothing, Nothing, nullptr}));
    P::Prefetch(ids);
    for (unsigned i = 0; i < 3; ++i) Frame();
    assert(resolved.empty());
    Work(); FrameWork(); FrameWork();
    assert(resolved.size() == 2 && resolved[0] == "fobj_000" && resolved[1] == "fobj_001");
    // 頼まれた種類が先。
    assert(P::Show(&owner, 100, 1, 1));
    FrameWork();
    assert(resolved.back() == "fobj_100" && P::Get().id == 100 && !P::Get().ready);
    // 隠している間も進み、全部を 1 回ずつ引いて、終わったら毎フレームの処理から外れる。
    P::Hide(&owner);
    for (unsigned i = 0; i < 400; ++i) FrameWork();
    assert(resolved.size() == 175);
    P::Prefetch(ids);
    for (unsigned i = 0; i < 100; ++i) FrameWork();
    assert(resolved.size() == 175); // 覚えた分は引き直さない
    const auto calls = load_calls;

    // 表示中の種類を替える: 出すのをやめて 2 フレーム目に返し、次のフレームで作り始める。
    assert(P::Show(&owner, 1, 1, 1));
    unsigned frames = 0;
    while (!P::Get().ready) { FrameWork(); assert(++frames < 20); }
    assert(frames == 9 && load_calls == calls + 6 && submits == 1); // ヒープ 1・読む 6・準備 1・組み立てと表示 1
    assert(P::Show(&owner, 2, 1, 1));
    FrameWork(); assert(destroys == creates - 1 && submits == 1);
    FrameWork(); assert(destroys == creates);
    frames = 2;
    while (submits == 1) { FrameWork(); assert(++frames < 20); }
    assert(frames == 11 && shown_model == "fobj_002");

    // まだ出していない種類から替える: 読んでいる 1 本が終わったフレームで返し、次のファイルは読み始めない。
    assert(P::Show(&owner, 3, 1, 1));
    FrameWork(); FrameWork(); FrameWork(); FrameWork();
    assert(in_flight && creates == destroys + 1);
    stuck = true;
    assert(P::Show(&owner, 4, 1, 1));
    for (unsigned i = 0; i < 5; ++i) FrameWork();
    assert(creates == destroys + 1); // 読み込みの途中では返さない
    stuck = false;
    FrameWork(); assert(creates == destroys && !in_flight);
    frames = 0;
    const auto before = submits;
    while (submits == before) { FrameWork(); assert(++frames < 20); }
    assert(frames == 9 && shown_model == "fobj_004");

    // 出せない種類（名前・ファイルが無い）。
    assert(P::Show(&owner, 200, 1, 1));
    for (unsigned i = 0; i < 4; ++i) FrameWork();
    assert(P::Get().id == 200 && P::Get().unavailable);
    assert(P::Show(&owner, 201, 1, 1));
    for (unsigned i = 0; i < 4; ++i) FrameWork();
    assert(P::Get().id == 201 && P::Get().unavailable);

    // 役場は村の見た目が変わったら、新しいモデルで引き直す。
    for (look = 0; look < 2; ++look) {
        assert(P::Show(&owner, 0x50, 1, 1));
        for (unsigned i = 0; i < 14; ++i) FrameWork();
        assert(P::Get().ready && shown_model == (look ? "sobj_officeA01" : "sobj_officeA00"));
        P::Hide(&owner);
        for (unsigned i = 0; i < 3; ++i) FrameWork();
        assert(creates == destroys);
    }
    // 止めた後は引かない。
    const auto count = resolved.size();
    const std::uint16_t more[] = {180, 181};
    P::Prefetch(more); P::StopPrefetch();
    for (unsigned i = 0; i < 4; ++i) FrameWork();
    assert(resolved.size() == count);
    P::Feature().Shutdown();
    core::frame::Global().Reset();
    std::cout << "preview: OK\n";
}
