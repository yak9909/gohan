#pragma once
#include <cstdint>

namespace gohan::game::island_test_trip {
// 明示開始時の本人。検索試験中だけ保持し、終わったら呼出元が消す。
struct Owner {
    std::uintptr_t save=0, net=0;
    std::uint32_t key=0;
    unsigned slot=4;
    constexpr bool Valid() const { return save && net && key && slot<4; }
};
enum class Phase { Unavailable, Home, Travelling, Island, Returning, OtherOwner };
// 通常の一覧検索を開始できる状態でだけ本人の情報を取得する。
bool Capture(Owner &out);
// Home は純正の場面と通信の後始末が済み、次の通常検索を開始できる時だけ。
// Island は純正参加成立済み。部屋のIDと受信結果は island_identity の読取で別途照合する。
// ゲームのフレームからのみ呼び、ゲームへの書込み・通信要求は行わない。
Phase Read(const Owner &owner);
}