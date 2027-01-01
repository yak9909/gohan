#pragma once
#include "game/backup_data.hpp"
#include "game/unlock_machine_boat_owner.hpp"

// バックアップの、ゲームの側。ゲームのスレッドから。
namespace gohan::game::backup {
// 今の庭のメモリ。owner を確かめた直後の、同じフレームの中だけで使う。
class LiveSource final : public Source {
  public:
    explicit LiveSource(const save_unlock::Owner &owner) : garden_(owner.garden) {}
    bool Read(std::uint32_t offset, void *out, std::uint32_t bytes) override;
  private:
    std::uintptr_t garden_;
};
bool Wire();
bool SaveIdle(); // ゲームがセーブの読み書きをしていない
// 始めた時と同じ人・村で、ゲームの画面が閉じている時だけ書く。書く先を全部確かめてから書き、読み直して確かめる。
Result Restore(const save_unlock::Owner &owner, Kind kind, unsigned index, const Bytes &payload, save_unlock::Refusal &why);
// ベストフレンド。ゲームが持つ中身を写す・替えて、ゲーム自身の保存の処理でファイルへ書く。
bool ReadFriends(const save_unlock::Owner &owner, Bytes &payload);
bool SumFriends(const save_unlock::Owner &owner, std::uint32_t &sum); // 今の中身の検査値。写しを作らずに、変わったかを見る
Result CheckFriends(const save_unlock::Owner &owner, const Bytes &payload); // 持ち主と検査値。Unsupported は別の人の物
Result StartFriends(const save_unlock::Owner &owner, const Bytes &payload, save_unlock::Refusal &why);
enum class Writing { Busy, Done, Failed };
Writing StepFriends(); // StartFriends が成功した後、毎フレーム
} // namespace gohan::game::backup
