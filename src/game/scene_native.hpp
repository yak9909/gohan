#pragma once
#include "game/scene_resources.hpp"
#include "game/instanced_draw.hpp"
#include "game/material_tint.hpp"
#include <array>
namespace gohan::game::scene {
class Native final : public Backend, public instance::Backend {
  public:
    // Destroy が呼べない読み込み中の状態は、デストラクタでも返さない。
    ~Native() override = default;
    Identity Current() override;
    heap::Room Room() override;
    bool Create(const Plan &, std::uint32_t) override;
    int Load(std::size_t) override;
    bool Setup(std::size_t) override;
    bool Find(const Plan &) override;
    bool Build() override;
    void Destroy() override;
    void Wait() override;
    bool Prepare(std::uintptr_t, const instance::Matrix &) override;
    void ResetMatrixCache(std::uintptr_t) override;
    void Meshes(std::uintptr_t) override;
    bool Material(material::View &);
    // 自前の体の材質（本体は体ごとの写し）。型を確かめた物だけ、先頭から最大 out の数。
    unsigned Materials(std::uintptr_t *out, unsigned capacity);
    // 全部の体のアニメを進める。
    void Animate();
    // 以後の Prepare・Meshes・Material・Materials・Submit が使う体を選ぶ（作れていない体は選べない）。
    bool Use(unsigned body);
    bool Has(unsigned body) const;
    // 体をそのフレームの通常の描画へ出す（行列を書いて世界行列を更新してから）。毎フレーム呼ぶ。
    // 出すのをやめてから壊すまで、2 フレーム以上あけること。
    bool Submit(const instance::Matrix &);
    static bool PositionMatrix(const std::array<float, 3> &, instance::Matrix &);
    // 番号で選んだ時の、ファイルの中のモデルの数と、選んだ名前。
    unsigned ModelCount() const;
    const char *ModelName() const;
    static void Pause();
    static void Resume();
    struct State;
  private:
    State *state_ = nullptr;
};
} // namespace gohan::game::scene
