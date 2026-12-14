#pragma once
#include "game/generated/api.hpp"
#include "game/native_input.hpp"
#include <cstdint>

// マップエディターのモード一覧 = 村の地図の右の建物一覧（map_village.arc の list_00）を、ゲームの関数でそのまま組む。
// ゲームとの違いは 開閉できない・ずっと開いている・選択を解除できない・アイコンを描かない の 4 つ。
// 見た目は 矢印とページ送りを隠す・真ん中を切って 4 行分に詰める・左の画面外へはみ出させる・文字を右寄せ・全体を 20 下げる。
// 行の選択・音・押した見た目は一覧のボタンの部品が決める。部品はゲームのタッチを読むので、回す間だけ一覧の指を書いて戻す。
namespace gohan::game {
class MapModeList {
  public:
    static constexpr unsigned Rows = 4; // 配置・削除・選択・スポイト
    MapModeList() = default;
    MapModeList(const MapModeList &) = delete;
    MapModeList &operator=(const MapModeList &) = delete;
    // 読み込み（終われば true）。書体が取れなければ Failure を立てる。
    bool LoadStep();
    // 組み立て（1 フレームに 1 段、終われば true）。heap_ok はnw::lyt のヒープに余裕があるか。
    bool BuildStep(bool heap_ok, unsigned mode);
    const char *Failure() const { return failure_; }
    bool Built() const { return built_; }
    void Enter();
    void Leave();
    bool Animating() const { return built_ && anim_ >= 0; }
    // 毎フレーム。mode は今のモード、held・x・y は一覧の指。決まった行（無ければ −1）を返す。
    int Frame(unsigned mode, bool held, int x, int y);
    void Draw();
    void Detach();
    // 一覧が受け持つ矩形（出入りの途中は受けない）。
    bool Contains(int x, int y) const;
    void Destroy();
  private:
    std::uint8_t *Node(unsigned row) { return list_ + 8964 + 224 * row; }
    void *RowControl() { return list_ + 8736; }
    bool Shape();
    void PlayDecideSound(unsigned row);
    void RestoreSelectedLook(unsigned row);
    alignas(8) std::uint8_t holder_[584]{};      // ArcResAccReader（map_village.arc）
    alignas(8) std::uint8_t layout_[332]{};      // ssys::ma::lyt::Layout
    alignas(8) std::uint8_t list_[10568]{};      // BsMenuMapList
    NativeTouch touch_;
    generated::NwLytPicture *arrow_ = nullptr;   // 紙の下の段に借りた矢印（壊す前に材質を戻す）
    generated::NwLytMaterial *arrow_material_ = nullptr;
    const char *failure_ = "";
    unsigned step_ = 0;
    int anim_ = -1;
    bool holder_made_ = false, arc_loaded_ = false, layout_made_ = false, list_made_ = false, built_ = false;
};
} // namespace gohan::game
