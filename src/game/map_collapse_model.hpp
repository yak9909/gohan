#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <limits>

namespace gohan::game::map_collapse {
// 地図の窓の実測画素範囲。描画とタッチで同じ範囲を使う。
struct Box { int left=0, top=0, right=0, bottom=0; };
struct Context { std::uintptr_t identity=0; unsigned room=0; Box box{}; std::uint32_t epoch=0; };
struct MotionState { std::uintptr_t identity=0; unsigned room=0; int shift=0; std::uint32_t epoch=0; };
constexpr int Strip=16, Threshold=24;
// 村の印は村の生成時だけ立つ。他の種類は各画面の準備の印を見る。
constexpr bool NativeMapReady(unsigned kind, bool village_mark, bool screen_ready) {
    return kind<6 && (kind!=0 || village_mark) && screen_ready;
}
constexpr bool Valid(Box b) { return b.left>=0 && b.top>=0 && b.right<=320 && b.bottom<=240 && b.right-b.left>=64 && b.bottom-b.top>=64; }
constexpr int FoldShift(Box b) { return b.bottom-Strip; }
constexpr int MatchingShift(Context map,Context published,MotionState s) {
    return map.identity && map.identity==s.identity && map.room==s.room &&
        published.identity==map.identity && published.room==map.room && published.epoch==s.epoch ?
        std::clamp(s.shift,0,FoldShift(map.box)) : 0;
}
constexpr bool Inside(Box b,int x,int y) { return x>=b.left && x<b.right && y>=b.top && y<b.bottom; }
constexpr bool Handle(Box b,bool folded,int x,int y) {
    const int middle=(b.left+b.right)/2;
    if (x < middle-48 || x >= middle+48) return false;
    if (folded) return y>=0 && y<Strip;
    // 地図の下の中央から実際に掴めるよう、窓内の下48画素も取っ手にする。
    const int lo=std::max(b.top,b.bottom-48);
    const int hi=std::min(240,b.bottom+(b.bottom<=224 ? 16 : 0));
    return y>=lo && y<hi;
}
class Gesture {
public:
    bool Step(Context c, bool down, int x, int y, bool unavailable, bool visible=true) {
        const bool valid=!unavailable && c.identity && Valid(c.box);
        const bool changed=state_.identity!=c.identity || state_.room!=c.room || state_.epoch!=c.epoch;
        if (!valid || changed) {
            // 中断した指を純正に渡さない。次の新しい押下から取り直す。
            if (captured_ && down) ignore_=true;
            captured_=false; state_={}; folded_=false;
            if (valid) {state_.identity=c.identity;state_.room=c.room;state_.epoch=c.epoch;}
        }
        if (!down) {
            if (captured_ && valid) {
                const int move=start_y_-last_y_;
                if (move>=Threshold) folded_=true;
                else if (move<=-Threshold) folded_=false;
                state_.shift=folded_ ? FoldShift(c.box) : 0;
            }
            captured_=false;ignore_=false;previous_=false;
            return false;
        }
        if (ignore_ || !valid) { previous_=true; return ignore_; }
        if (!previous_) {
            // 縮小が一時失敗して通常位置に描かれている時も、見える取っ手から戻せる。
            if (Handle(c.box,folded_,x,y) || (folded_ && !visible && Handle(c.box,false,x,y))) {
                captured_=true;start_y_=last_y_=y;start_shift_=state_.shift;
            } else if (folded_ && visible && (Inside(c.box,x,y) || (x>=c.box.left && x<c.box.right && y<Strip))) {
                // 隠した地図上の純正ボタン・ワープを誤操作しない。
                ignore_=true;
            }
        }
        previous_=true;
        if (captured_) {
            last_y_=std::clamp(y,0,239);
            state_.shift=std::clamp(start_shift_+start_y_-last_y_,0,FoldShift(c.box));
        } else if (folded_) state_.shift=FoldShift(c.box);
        return captured_ || ignore_;
    }
    MotionState State() const { return state_; }
private:
    MotionState state_{};
    int start_y_=0,last_y_=0,start_shift_=0;
    bool previous_=false,captured_=false,folded_=false,ignore_=false;
};
// 両目の描画の間で失敗したら下画面は展開へ戻す。右目の無い描画も左目の成功で使える。
class Eyes {
public:
    void BeginLeft(){left_=ready_=false;}
    bool MayDraw(bool left)const{return left || left_;}
    void Finish(bool left,bool success){if(left || !success)left_=success;ready_=left_&&success;}
    bool Ready()const{return ready_;}
private:
    bool left_=false,ready_=false;
};
// PICA200 の回転済み直交投影：clip X は画面の上方向、clip Y は画面の左方向。
// 既存投影の行と同次wの線形結合で、記録済みモデル行列・paneを変更しない。
struct Presentation { float scale_x=1,scale_y=1,translate_x=0,translate_y=0; Box clip{}; int width=320,height=240; };
constexpr Presentation Bottom(int shift,Box window) {
    return {1,1,0,2.f*float(shift)/240.f,{0,0,320,std::clamp(window.bottom-shift,0,240)},320,240};
}
constexpr Box MiniBox{266,138,394,234};
constexpr Presentation Mini() {
    return {128.f/400.f,96.f/240.f,-2.f*130.f/400.f,-2.f*66.f/240.f,MiniBox,400,240};
}
inline void TransformProjection(float (&m)[4][4], const Presentation &p) {
    for (int i=0;i<4;++i) {
        m[0][i]=p.scale_y*m[0][i]+p.translate_y*m[3][i];
        m[1][i]=p.scale_x*m[1][i]+p.translate_x*m[3][i];
    }
}
// 原のシザー矩形も新しい画素座標へ写し、その後、自分の窓と交差させる。
inline Box TransformClip(Box original,const Presentation &p,bool mini,int shift) {
    const float sx=mini ? .4f : 1.f, sy=sx;
    const int ox=mini ? MiniBox.left : 0, oy=mini ? MiniBox.top : -shift;
    return {std::max(p.clip.left,int(std::floor(ox+original.left*sx))),
        std::max(p.clip.top,int(std::floor(oy+original.top*sy))),
        std::min(p.clip.right,int(std::ceil(ox+original.right*sx))),
        std::min(p.clip.bottom,int(std::ceil(oy+original.bottom*sy)))};
}
constexpr bool Nonempty(Box b){return b.left<b.right && b.top<b.bottom;}
// 純正のシザー欄は画面右下原点、両軸逆向きの位置と幅・高さ。
// 上左原点の操作座標のまま書くと、地図を右下に投影しても左上で切り取ってしまう。
struct NativeScissor { float x=0,y=0,w=0,h=0; };
inline Box DecodeScissor(NativeScissor s,int width,int height) {
    if(!std::isfinite(s.x)||!std::isfinite(s.y)||!std::isfinite(s.w)||!std::isfinite(s.h)||
        std::abs(s.x)>4096 || std::abs(s.y)>4096 || s.w<=0 || s.h<=0 || s.w>4096 || s.h>4096)return {};
    const float r=width-s.x,b=height-s.y;
    return {std::clamp(int(std::floor(r-s.w)),0,width),std::clamp(int(std::floor(b-s.h)),0,height),
        std::clamp(int(std::ceil(r)),0,width),std::clamp(int(std::ceil(b)),0,height)};
}
constexpr NativeScissor EncodeScissor(Box b,int width,int height) {
    return {float(width-b.right),float(height-b.bottom),float(b.right-b.left),float(b.bottom-b.top)};
}
// 純正のGPUリスト管理が持つ固定長の先頭欄。バッファ本体と使用済み範囲を分ける。
struct GpuList {
    std::uint32_t id=0,base=0,capacity=0,used=0,unknown=0,submitted=0,queue=0,queue_capacity=0,queue_count=0;
    constexpr bool Valid() const {
        return id && base && capacity && !(base&7u) && capacity<=UINT32_MAX-base &&
            used<=capacity && queue_count<=queue_capacity && (!queue_capacity || queue);
    }
    constexpr bool RecordFits(unsigned id_, unsigned declared, unsigned offset, unsigned bytes,
                              unsigned gx_offset, unsigned gx_count) const {
        return Valid() && id_==id && declared==capacity && offset<=used && bytes<=used-offset &&
            gx_offset<=queue_count && gx_count<=queue_count-gx_offset;
    }
    constexpr bool Current(std::uintptr_t cursor,std::uintptr_t end) const {
        return Valid() && cursor>=base && cursor<=end && end==base+capacity && !(cursor&7u);
    }
};
static_assert(sizeof(GpuList)==36);
// ARM32 の加算が折り返して小さく見えないように、記録と転送欄の合計を検査する。
inline constexpr bool AddReplayBudget(std::uint32_t bytes,unsigned gx,std::uint32_t &total,unsigned &total_gx) {
    constexpr auto max=std::numeric_limits<std::uint32_t>::max();
    if(!bytes || bytes>0x7FFFFFFFu || gx>16 || total>max-bytes-2048u || total_gx>max-gx-2u)return false;
    total+=bytes+2048u;total_gx+=gx+2u;return true;
}
inline constexpr bool FitsReplayBudget(std::size_t available,std::uint32_t bytes,unsigned gx,unsigned count,unsigned capacity,
                                       bool peers,std::size_t renderer_bytes) {
    if(count>capacity || gx>capacity-count || 32u>capacity-count-gx)return false;
    const auto reserve=peers?std::max<std::size_t>(renderer_bytes,0x40000u):renderer_bytes;
    if(available<reserve)return false;
    available-=reserve;
    if(available<4096u)return false;
    available-=4096u;
    const std::size_t peer=peers?53248u:0u;
    return available>=peer && available-peer>=bytes;
}
} // namespace gohan::game::map_collapse
