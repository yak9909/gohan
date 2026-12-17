#pragma once
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include <cstddef>

// プレイヤーの部品（体・顔・頭・服など）の枠を貸す、ゲームの管理役。ゲームのスレッドから。
// 1 枠でも返し忘れると、部屋を移る時に管理役が永久に待ち、ロードが終わらない。必ず Release で返す（印だけ消すのも駄目）。
namespace gohan::game::player_banks {
using namespace generated;
// 管理役の中の、種類ごとの表の位置。
inline constexpr unsigned BanksInManager = 24, Body = 0, Face = 156, Head = 4148;
inline constexpr unsigned SlotsInTable = 12, FaceSlotBytes = 284, HeadSlotBytes = 1304;
static_assert(sizeof(BankHandle) == 8 && sizeof(BankTable) == 12 && sizeof(PlayerFaceSlot) == FaceSlotBytes);

inline std::uintptr_t Manager() { return reinterpret_cast<std::uintptr_t>(*reinterpret_cast<g_BsPlayerMgr_t *>(g_BsPlayerMgr_addr)); }
inline BankTable *Table(std::uintptr_t manager, unsigned offset) { return reinterpret_cast<BankTable *>(manager + BanksInManager + offset); }
inline PlayerFaceSlot *FaceSlot(BankTable *table, unsigned index) {
    return reinterpret_cast<PlayerFaceSlot *>(reinterpret_cast<std::uintptr_t>(table) + SlotsInTable + FaceSlotBytes * index);
}
inline bool Holds(const BankTable *table, const BankHandle &handle) {
    return handle.table == table && unsigned(handle.index) < table->slot_count;
}
// 返し終えたら true。下ろすのに数フレーム掛かるので、true になるまで毎フレーム呼ぶ。
inline bool Release(BankTable *table, BankHandle &handle) {
    return !Holds(table, handle) || reinterpret_cast<BankTable_Release_t>(BankTable_Release_addr)(table, &handle) != 0;
}
// 顔は、読み込みを先に止める。
inline void CancelFace(BankTable *table, const BankHandle &handle) {
    if (Holds(table, handle)) reinterpret_cast<PlayerFaceSlot_Unload_t>(PlayerFaceSlot_Unload_addr)(FaceSlot(table, unsigned(handle.index)));
}
// 自分の通信番号のセーブ。よその村へ来ている時は、ヒープでなく固定の領域にある。
inline AcnlPlayerSave *OwnSave() {
    const unsigned index = player::LocalIndex();
    if (index > 3) return nullptr;
    auto *save = reinterpret_cast<Save_GetPlayerByOnlineSlot_t>(Save_GetPlayerByOnlineSlot_addr)(index);
    return memory::Readable(reinterpret_cast<std::uintptr_t>(save), sizeof(AcnlPlayerSave)) ? save : nullptr;
}
inline bool IsBoy(const AcnlPlayerSave &save) { return !(save.gender_flags & 1u); }
inline constexpr unsigned ActorModel = 436; // プレイヤーの実体の中の PlayerModel
inline PlayerModel &Model(void *actor) { return *reinterpret_cast<PlayerModel *>(static_cast<std::uint8_t *>(actor) + ActorModel); }
static_assert(sizeof(PlayerModel) == 624 && offsetof(PlayerModel, body_node) == 120 && offsetof(PlayerModel, head) == 348 &&
              offsetof(PlayerModel, tan) == 448 && offsetof(PlayerModel, outfit) == 512 && offsetof(PlayerModel, hair_style) == 548);
} // namespace gohan::game::player_banks
