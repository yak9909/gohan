#pragma once
#include <cstdint>
#include <span>

// 村の建物（公共事業・役場・店・家）を置く・消す・動かす。消した・動かした後の当たり判定をその場で直す。
//
// ゲームの設置関数は足元の属性・セーブの表・占有まで自分で書く。消す・動かす時は表を書き換えた後に
// 「区画の地形属性を素に戻して建物表から押し直す」と「占有マップを書き直す」を呼ぶと、再起動と同じ状態になる。
// 見た目（建物の実体）は部屋を読み直さずに、読み込みの段が 1 件ずつやる「位置 → 高さ → 生成 → 管理役の一覧へ」を
// 写して作る。消す時は一覧から抜いてから削除を要求する。その場で作れない物だけ部屋を読み直す。
// 全部ゲームのスレッド（毎フレームの接続）から呼ぶ。
namespace gohan::game::town {
inline constexpr unsigned Slots = 56;
inline constexpr std::uint16_t EmptyId = 0xFC; // これ未満は全部「建物」
inline constexpr unsigned Stands = 8;          // マイデザインの看板・顔出し看板

struct Slot { std::uint16_t id; std::uint8_t x, y; };
static_assert(sizeof(Slot) == 4);

enum class Result : std::uint8_t {
    Ok, NotInVillage, NoSaveData, NoPlayer, InvalidId, NoFreeSlot, NoSelection, EmptySlot, NoFreeStand,
    TooManyKinds, // 共有の資源の枠に入りきらない種類数になる（ゲーム自身の読み込みが落ちる）
    NoHeapRoom,   // 役場・店などが借りる親ヒープに余裕が無い
    MapLimit,     // 地図のアイコンがゲームでも落ちる数になる
    Busy,         // 前の操作（移動の置き直し待ち）が終わっていない
};
// その場で作れず部屋を読み直した理由。
enum class ReloadWhy : std::uint8_t { None, NoManager, Special, SharedPoolFull, ParentHeapLow, SpawnFailed, ActorNotFound };
// 下画面の地図の建物アイコンをどうしたか。
enum class MapState : std::uint8_t { Untouched, Refreshed, NotFound, Full };

struct Outcome {
    Result result = Result::Ok;
    bool reloaded = false;
    ReloadWhy why = ReloadWhy::None;
    MapState map = MapState::Untouched;
    bool pending = false; // 移動の置き直しを待っている。結果は Step が返す
};

// 設置の余裕。used / slots は建物表の使用数と枠。kinds_left は共有の資源の枠を使う建物の、新しい種類の残り。
// parent_free / parent_total は役場・店などが借りる親ヒープの空きと大きさ（バイト）。
struct Capacity {
    bool valid = false;
    unsigned used = 0, slots = Slots, kinds_left = 0;
    std::uint32_t parent_free = 0, parent_total = 0;
};

// ---- 計算だけ（PC でも試す）----
namespace rules {
inline constexpr unsigned MaxSharedKinds = 0x40 / 2 - 2; // 64 枠・1 種類 2 枠、2 種の余裕
inline constexpr unsigned MapPoolA = 10, MapPoolB = 8, MapCrashA = 18, MapPendingReserve = 1;
inline constexpr std::uint32_t ParentReserve = 0x40000; // 役場・店を置く前に親ヒープに残す空き
bool IsBuilding(std::uint16_t id);
bool IsDesignStand(std::uint16_t id);
bool IsSpecial(std::uint16_t id); // 読み込みの段が別に扱う id。部屋の読み直しに任せる
// 地図のアイコンの枠: 'A'・'B'・'F'（固定）・'-'（無し）。
char MapPool(std::uint16_t id);
void CountMapPools(std::span<const Slot> slots, unsigned &a, unsigned &b);
bool MapWouldCrash(unsigned a, unsigned b);
bool UsesSharedPool(std::uint32_t profile);
// 共有の資源の枠を使う種類の数。extra（EmptyId なら無し）も 1 種として足す。profile は id から引く関数。
unsigned SharedKinds(std::span<const Slot> slots, std::uint16_t extra, std::uint32_t (*profile)(std::uint16_t));
int NearestTo(std::span<const Slot> slots, unsigned x, unsigned y);
bool HasFreeSlot(std::span<const Slot> slots);
} // namespace rules

// ---- ゲームを読む・書く（ゲームのスレッド）----
bool InVillage();
bool ReadSlots(Slot (&out)[Slots]);
const char *NameOf(std::uint16_t id); // ゲームの表の名前。無ければ ""
int NameMessage(std::uint16_t id); // 建物名の文の番号（STR_Fobj_name の中）。無ければ -1
bool PlayerTile(unsigned &x, unsigned &y);
int SlotAtTile(unsigned x, unsigned y); // 占有マップから。無ければ -1
Capacity ReadCapacity();
bool IsBridge(std::uint16_t id);
float SpawnHeight(std::uint16_t id, unsigned x, unsigned y);  // 建物の実体の高さ（橋は持ち上げる）
float CursorHeight(std::uint16_t id, unsigned x, unsigned y); // カーソルの高さ（橋は村の川の段で一定）

// 変える。Move は古い実体のメモリが返るのを待つことがあり、その時は pending を立てて返す。
// pending の間は Step を毎フレーム呼ぶ（結果を返したら pending が下りる）。ほかの操作は Busy。
Outcome Place(std::uint16_t id, unsigned x, unsigned y);
Outcome Remove(unsigned slot);
Outcome Move(unsigned slot, unsigned x, unsigned y);
Outcome Rebuild(); // 表は変えずに当たり判定と占有だけ作り直す
bool Pending();
Outcome Step();
// 建物の実体を消す・作り直す前に、光らせている材質を戻してもらう口（BuildingHighlight が登録）。
void ForgetHeights(); // 部屋を移らずに地形が替わった時に呼ぶ。橋の高さを数え直す
void SetBeforeVisualChange(void (*clear)());
} // namespace gohan::game::town
