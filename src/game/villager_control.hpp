#pragma once
#include "game/patch_set.hpp"
#include <array>
#include <cstdint>

// 屋外の住民の動きを預かる（開発版だけ）。ゲームのスレッドから呼ぶ。
// 住民は自分のふるまいの表を毎フレーム引いて動く。その表を自前の物に向けるだけで、コードは書き換えない。
// 通信中は、自分の側が担当している住民だけを動かす。
namespace gohan::game::villager {
enum class Event {
    None,
    Arrived,    // 着いた（count 人）
    NoPath,     // 道が無い
    Stuck,      // 途中で進めなくなった
    Lost,       // ゲームがふるまいを切り替えた（話しかけた時など）か、住民がいなくなった
    Felled,     // 木を切り倒した（count 本）
    NoTree,     // 近くに切れる木が無い
    TreeNoPath, // どの木の隣へも行けない
    ChopFailed, // 途中で切れなくなった
    Dug,        // 掘り起こした（count 個）
    NoTarget,   // 近くに掘り起こせる物が無い
    TargetNoPath, // どの物の隣へも行けない
    DigFailed,  // 途中で掘れなくなった
    NoPlace,    // 品を置けるマスが近くに無い
    NoVillager, // 品を置きに行ける住民がいない
    PlansLost,  // PlaceFor で預かった品を置き切る前に、村の屋外を離れた（count 個）
};
struct Note { Event event = Event::None; unsigned count = 0; };
enum class Target { Near, All }; // 一番近い 1 人 / 外にいる全員
enum class NearFrom { Villager, Player }; // 木や掘る物を、誰に近い順で探すか
Result Wire(); // 起動時に、使う関数を照合する
// 通信中で、住民を動かす役が相手の側にあるか。同じ場所にいる 1 台だけがその役で、その人が場所を移ると、残った人へ移って戻らない。
bool OtherSideLeads();
void SetTarget(Target value); // 下の Hold・ChopTree・KeepChopping・DropForPlayer の対象
void SetNearFrom(NearFrom value); // ChopTree・KeepChopping・DigNearby の探し方。次に探す時から効く
// 住民を預かって立ち止まらせる / 普段の動きへ戻す。
Result Hold();
void Release();
bool Holding();
bool Outside(); // 住民がいる屋外か
// 止めている住民を、この位置のマスへ歩かせる。2 人目からは近くの別のマスへ。いなければ NotReady。
Result WalkTo(const std::array<float, 3> &position);
// 仕事中の住民には、済んだ後の順番待ちとして頼む（WalkTo・ChopTree・DigNearby）。遠くにいて見えない住民にも頼める。
// オノで近くの木を 1 人 1 本ずつ切り倒させる。同じ木へは行かせない。止めていない住民は、済んだら放す。
Result ChopTree();
// スコップで、近くの切り株・低木・苗・埋まっている品を 1 人 1 つずつ掘り起こさせる。埋まっていた品は、3 秒見せてからしまう（消える）。
Result DigNearby();
// ON の間、近くの切れる木を切り続けさせる。
Result KeepChopping(bool on);
bool KeepingChopping();
// ON の間、持ち物の画面から地面へ置こうとした品を、プレイヤーの代わりに住民が置きに行く。持ち物の品は減らない。
Result DropForPlayer(bool on);
bool DroppingForPlayer();
// DropForPlayer が ON の間、このマスへ置く仕事を預かる。預かれば true。住民が置けないマスは、最後に直接置く。
bool PlaceFor(int x, int y, std::uint32_t item);
bool Planned(int x, int y, std::uint32_t &value); // 預かっていてまだ置いていないマスか
bool Unplan(int x, int y);                        // 取りやめる
// 村の外にいる住民を自分の周りへ移す / 家の中にいる住民を外へ出す。count は対象にした人数。
Result Gather(unsigned &count);
Result SendOut(unsigned &count);
// 外にいる対象の住民を家に帰す。1 時間は出てこない（「外へ出す」で呼べば出る）。
Result SendHome(unsigned &count);
void Step();           // 毎フレーム 1 回
bool Take(Note &note); // 起きた事を 1 つずつ取り出す
void Shutdown();       // ゲームを止めた間に呼ぶ
} // namespace gohan::game::villager
