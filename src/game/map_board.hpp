#pragma once
#include "game/lyt/arc_layout.hpp"
#include "game/panel_content.hpp"
#include <cstdint>
#include <memory>
#include <span>

// マップエディターの下画面（模様替えの画面と同じ chip.arc の盤面とコマ）。
// 盤面は大きさのアニメの 8×8 を焼いてから 7×7 に書き換え、扉・窓・投函ボタンを隠す。コマはアイテム（C）と建物（P）。
// 組み立ては 1 フレームに 1 段。全部ゲームのスレッドで触る。
namespace gohan::game {
class MapBoard final : public PanelContent {
  public:
    static constexpr int View = 7;
    static constexpr unsigned MaxChips = 224;
    // コマの種類（色）。Building は最後。
    enum Kind : std::uint8_t { Item, Fgobj, Rock, Flower, Yellow, Buried, Design, Building, Kinds };
    enum Look : std::uint8_t { Plain, Selected };
    struct Want { int x, y; std::uint8_t kind, look; };

    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override;
    void Draw() override;
    void Detach() override;
    void Reset() override;

    // 毎フレーム（Update の前）: 盤面の左上と、出すコマ。
    void SetChips(std::span<const Want>, int vx, int vy);
    // 盤面の中心（下画面の中心を原点、y は上が正）。組み終わる前は false。
    bool Origin(float &x, float &y) const;
    // 出入りのアニメの途中（タッチを受けない）。
    bool Moving() const;
    bool Live() const { return built_ && !abandoned_; }
    // 組み立ての失敗の文言（無ければ空）。
    const char *Failure() const { return failure_; }

  private:
    struct Chip {
        lyt::ArcLayout layout;
        std::uint8_t kind = 0, look = Plain;
        bool used = false;
        int x = 0, y = 0;
        generated::NwLytPane *all = nullptr, *rotate = nullptr, *button = nullptr;
    };
    enum Anim : std::uint8_t { Touch, Select, Drag, Drop2, Loop, Anims };
    bool Fail(const char *why) { failure_ = why; return false; }
    bool BuildBoard();
    bool Expand();
    bool BuildChip(Chip &, std::uint8_t kind);
    void Assign();
    void Calc(Chip &, std::uint8_t look);
    lyt::Arc arc_;
    lyt::ArcLayout board_;
    lyt::InOut motion_;
    generated::NwLytPane *room_ = nullptr;
    generated::UiAnim anims_[Anims]{};
    bool anims_made_ = false;
    std::unique_ptr<Chip[]> chips_;
    unsigned made_ = 0;
    Want wants_[MaxChips]{};
    unsigned want_count_ = 0;
    Chip *order_[MaxChips]{};
    unsigned order_count_ = 0;
    int vx_ = 0, vy_ = 0;
    unsigned frame_ = 0;
    int room_id_ = -1;
    const char *failure_ = "";
    bool built_ = false, shown_ = false, abandoned_ = false;
};
} // namespace gohan::game
