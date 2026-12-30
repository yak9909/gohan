#pragma once
#include <array>
#include <cstdint>
#include <cstddef>

namespace gohan::game::reaction_book::detail {
inline constexpr std::array<std::uint8_t,40> Normal{
    1,2,3,4,5,6,7,8,9,10,11,12,13,14,16,17,18,19,20,21,
    22,23,24,25,26,27,28,29,30,32,33,36,38,39,40,41,42,43,44,46
};
inline constexpr std::array<std::uint8_t,24> Extra{
    0x0F,0x1F,0x22,0x23,0x25,0x2D,0x2F,0x30,0x31,0x32,0x33,0x34,
    0x35,0x36,0x37,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,0x40
};
inline constexpr unsigned Slots = 20, PageCount = 4, IconSide = 32, IconPixels = IconSide * IconSide;
// 純正の40物理枠・片矢印の記録予算。追加するのはもう片方の同じ純正矢印の組だけ。
// 元の全体2組分に状態再設定・整列の余裕16KiBを付ける。GXの転送追加はない。
inline constexpr unsigned StockRecordBytes = 0x6000, ExpandedRecordBytes = 0x10000, QueueBytes = 28;
static_assert(ExpandedRecordBytes >= 2 * StockRecordBytes + 0x4000);
// 仮想表は記録関数のNOPを含む入口を持つ（関数本体から4B前）。
constexpr bool StockLayout(std::uintptr_t table,std::uintptr_t record,std::uintptr_t replay) {
    return table==0x008F1F54 && record==0x005686D0 && replay==0x005682DC;
}
struct Record {
    std::uintptr_t list=0, base=0, queue=0;
    unsigned id=0, capacity=0, layoutCapacity=0, used=0, offset=0, bytes=0;
    unsigned queueCapacity=0, queueUsed=0, gxOffset=0, gxCount=0;
    bool safe=false;
    bool operator==(const Record &) const = default;
};
constexpr bool ValidRecord(const Record &r) {
    return r.safe && r.id && r.list && r.base && !(r.base & 15u) &&
        (r.capacity==StockRecordBytes || r.capacity==ExpandedRecordBytes) &&
        r.capacity==r.layoutCapacity && r.base<=UINTPTR_MAX-r.capacity-QueueBytes &&
        r.queue==r.base+r.capacity && r.used<=r.capacity && r.offset<=r.used &&
        r.bytes<=r.used-r.offset && r.queueCapacity==1 && !r.queueUsed && !r.gxOffset && !r.gxCount;
}
// 先に本当の領域を確保してから既存リストを更新する。純正のIDやリンクは変更しない。
// ポートの交換以降はゲーム所有。失敗で元の実体・容量に触れず、余計な確保だけ返す。
template<class Port> bool EnsureRecord(Port &port) {
    const auto before=port.Observe();
    if (!ValidRecord(before)) return false;
    if (before.capacity==ExpandedRecordBytes) return true;
    const auto fresh=port.Allocate(ExpandedRecordBytes+QueueBytes);
    if (!fresh) return false;
    const auto reject=[&] { port.Free(fresh); return false; };
    if (fresh>UINTPTR_MAX-ExpandedRecordBytes-QueueBytes) return false;
    // allocatorが異常で既存領域と重なった場合、他者の領域を返すこともしない。
    if (fresh<before.queue+QueueBytes && before.base<fresh+ExpandedRecordBytes+QueueBytes) return false;
    if (!(port.Writable(fresh,ExpandedRecordBytes+QueueBytes)) || (fresh&15u) || port.Observe()!=before) return reject();
    port.Copy(fresh,before.base,before.used);
    port.Copy(fresh+ExpandedRecordBytes,before.queue,QueueBytes);
    if (port.Observe()!=before) return reject();
    port.Commit(before,fresh);
    port.Free(before.base);
    return true;
}
constexpr unsigned ExtraIndex(unsigned page, unsigned slot) {
    return page < 2 || page >= PageCount || slot >= Slots ? Extra.size() : (page - 2) * Slots + slot;
}
constexpr unsigned ExtraId(unsigned page, unsigned slot) {
    const auto i = ExtraIndex(page,slot);
    return i < Extra.size() ? Extra[i] : 0;
}
// 左右の物理枠を使い回す。通常2ページの並べ替えは純正に任せる。
struct Pages {
    unsigned current = 0, lastNormal = 0;
    std::array<unsigned,2> side{0,1};
    unsigned Physical() const { return current & 1u; }
    bool Hidden() const { return current >= 2; }
    void Begin(unsigned physical) {
        current = lastNormal = physical & 1u;
        side = {0,1};
    }
    bool CanTurn(int direction, bool dragging) const {
        return direction == -1 ? current > 0 && (!dragging || current == 1) :
               direction == 1 && current + 1 < PageCount && (!dragging || current == 0);
    }
    bool Turn(int direction, bool dragging = false) {
        if (!CanTurn(direction,dragging)) return false;
        current = unsigned(int(current) + direction);
        side[Physical()] = current;
        if (!Hidden()) lastNormal = current;
        return true;
    }
    void Settled() {
        if (!Hidden()) side = {0,1};
    }
    unsigned Id(unsigned physicalIndex) const {
        if (physicalIndex >= 2*Slots || physicalIndex / Slots != Physical() || !Hidden()) return 0;
        return ExtraId(current,physicalIndex % Slots);
    }
};
constexpr unsigned Morton(unsigned x, unsigned y) {
    unsigned index = (y / 8 * 4 + x / 8) * 64;
    for (unsigned bit = 0; bit < 3; ++bit)
        index |= ((x >> bit) & 1u) << (2*bit) | ((y >> bit) & 1u) << (2*bit+1);
    return index;
}
// 3x5 の番号を自作。名前や絵が用意されていない反応には通常の絵を流用しない。
inline constexpr std::array<std::uint16_t,16> Digits{
    0x7B6F,0x2492,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,
    0x7BEF,0x7BCF,0x2BED,0x6BAE,0x7927,0x6B6E,0x79E7,0x79E4
};
constexpr bool DigitPixel(unsigned digit, unsigned x, unsigned y) {
    return digit < 16 && x < 3 && y < 5 && (Digits[digit] & (1u << (14-y*3-x)));
}
constexpr std::uint16_t IconPixel(unsigned id, unsigned x, unsigned y) {
    if (x < 2 || x > 29 || y < 2 || y > 29) return 0;
    // 濃紺の枠に黄色の番号。2桁をその場で識別できる。
    if (x == 2 || x == 29 || y == 2 || y == 29) return 0xFDBF;
    if (y >= 6 && y < 26) {
        const unsigned dy = (y-6)/4;
        if (x >= 3 && x < 15 && DigitPixel(id>>4,(x-3)/4,dy)) return 0xFF8F;
        if (x >= 17 && x < 29 && DigitPixel(id&15,(x-17)/4,dy)) return 0xFF8F;
    }
    return 0x235F;
}
inline void MakeIcon(std::uint16_t *pixels, unsigned id) {
    // 純正の絵と同じく、上の行から置く。
    for (unsigned y=0;y<IconSide;++y)
        for (unsigned x=0;x<IconSide;++x)
            pixels[Morton(x,y)] = IconPixel(id,x,y);
}
inline constexpr unsigned ImageBytes = IconPixels * sizeof(std::uint16_t) * Extra.size();
// 確保済みの不変画像は再利用する。全画像を書き戻せたときだけ描画に渡せる。
template<class Storage, class Allocate, class Validate, class Flush>
bool EnsureImages(Storage &storage, Allocate allocate, Validate validate, Flush flush) {
    if (storage.Get()) return true;
    if (!allocate()) return false;
    auto *pixels = static_cast<std::uint16_t *>(storage.Get());
    if (!pixels || !validate(pixels, ImageBytes)) {
        storage.Reset();
        return false;
    }
    for (unsigned i=0;i<Extra.size();++i) MakeIcon(pixels+i*IconPixels,Extra[i]);
    if (!flush(pixels, ImageBytes)) {
        storage.Reset();
        return false;
    }
    return true;
}
}
