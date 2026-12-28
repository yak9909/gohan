#include "game/map_players_rules.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace gohan::game::map_players;
int main() {
    const View town{7, 6, 40, 32, 0, 0, 0, 0, 140, 96, false};
    Point mark;
    assert(Project(town, 1792, 1536, mark) && mark.x == 0 && mark.y == -24);
    assert(Project(town, 0, 0, mark) && mark.x == -139 && mark.y == 94);
    assert(Project(town, 1e5f, 0, mark) == false);
    auto narrow = town; narrow.narrow = true;
    assert(Project(narrow, 0, 0, mark) && mark.x == -112);
    assert(!Project(View{}, 0, 0, mark));
    assert(!Project(town, std::numeric_limits<float>::infinity(), 0, mark));
    float m[3][4]{{1,0,0,4},{0,1,0,9},{0,0,1,1}};
    const float parent[3][4]{{.8f,0,0,300},{0,1,0,-90},{0,0,1,4}};
    Shift(m, parent, {10,20}); assert(m[0][3] == 12 && m[1][3] == 29 && m[2][3] == 1);
    assert(OverlapsOwn({3,4},{0,0},8,8));
    assert(!OverlapsOwn({9,4},{0,0},8,8));
    constexpr auto original=0x80FFFFFFu;
    for (unsigned i=0;i<4;++i) {
        assert((Tint(original,i)&0xFF000000u)==0x80000000u && Tint(original,i)!=original);
        assert(Tint(0x80000000u,i)==0x80000000u);
        for (unsigned j=i+1;j<4;++j) assert(Tint(original,i)!=Tint(original,j));
    }
    assert(Tint(original,4)==original);
    gohan::game::generated::NwLytMaterial native_material{}, copied_material{};
    gohan::game::generated::NwLytPicture native_picture{}, copy{};
    gohan::game::generated::NwLytTexMap texture{};
    native_material.variable_data = &texture; native_material.flags = 4;
    native_picture.material = &native_material; native_picture.uv_calculated = 1;
    native_picture.uv_output_count = 1; native_picture.uv_output[0][0] = .25f;
    native_picture.pane.global_mtx[0][3] = 4;
    native_picture.vertex_colors[0] = original;
    const auto saved_picture = native_picture;
    const auto saved_material = native_material;
    Clone(native_picture, parent, {10,20}, 2, copy, copied_material);
    assert(copy.material == &copied_material && copied_material.variable_data == &texture);
    assert(copy.vertex_colors[0] == Tint(original,2) && copy.pane.global_mtx[0][3] == 12);
    assert(copy.uv_calculated && copy.uv_output[0][0] == .25f && copy.uv_output_count == 1);
    OwnIconUV(copy, copied_material);
    assert(copy.uv_calculated && copy.uv_output_count == 1 && copied_material.flags & 4u);
    assert(copy.uv_output[0][0] == .25f && copy.uv_output[0][1] == .25f && copy.uv_output[0][2] == .5f && copy.uv_output[0][3] == 0.f);
    copied_material.flags = 0; copy.uv_output[0][0] = 0;
    assert(!std::memcmp(&native_picture, &saved_picture, sizeof(native_picture)));
    assert(!std::memcmp(&native_material, &saved_material, sizeof(native_material)));
    for (unsigned own=0;own<4;++own) for (unsigned slot=0;slot<4;++slot) {
        PeerState p{own,slot,15,1,1,slot,4,true,true};
        assert(Eligible(p)==(own!=slot)); p.mask=0; assert(!Eligible(p));p.mask=15;
        p.peer_room=2;assert(!Eligible(p));p.peer_room=1;p.remote=false;assert(!Eligible(p));p.remote=true;
        p.active=false;assert(!Eligible(p));p.active=true;p.state=3;assert(!Eligible(p));
        p.state=4;p.actor_slot=4;assert(!Eligible(p));
    }
    assert(DrawReserve(0,0,0)==0 && DrawReserve(4,0,0)==0 && DrawReserve(1,17000,0)==0);
    const auto size=DrawReserve(3,500,600); assert(size==21580);
    assert(Fits(4096,4096+size,size)); assert(!Fits(4096,4096+size-1,size));
    assert(!Fits(4097,999999,10) && !Fits(4096,1,10));
    assert(DrawReserve(3,16384,16384)==53248);
    assert(!Fits(4096,4096+size+FollowingReserve-1,size+FollowingReserve));
    assert(Fits(4096,4096+size+FollowingReserve,size+FollowingReserve));
    std::puts("map players: OK");
}
