#pragma once
#include "game/item_model_check.hpp"

// 市販の道具でメッシュを減らしたモデルには、アニメの一覧に、無くなったメッシュの表示の項目が残る。
// ゲームは番号を確かめず、一覧の終わりの先の値を書き込み先として覚える。表示のアニメを付けなければ何も起きないが、付けると無関係な所に書く。
namespace gohan::game::item_model {
// 無いメッシュを指す項目を、1 つ目のメッシュに付け替える。検査の前に使うので、読めない所は触らない。戻り値は替えた数。
inline unsigned TieMissingMeshes(std::uint8_t *data, std::size_t size) {
    const Cgfx f(data, size);
    if (!data || !f.Magic(0, "CGFX")) return 0;
    unsigned changed = 0;
    const auto models = f.Dict(0x1C);
    for (unsigned n = 0; models.ok && n < models.count; ++n) {
        const auto model = f.Value(models, n);
        const unsigned meshes = model ? f.Word(model + 180) : 0;
        const auto groups = meshes ? f.Dict(model + 40) : Cgfx::Dictionary{};
        for (unsigned g = 0; groups.ok && g < groups.count && g < 8; ++g) {
            const auto group = f.Value(groups, g);
            const auto members = group ? f.Dict(group + 16) : Cgfx::Dictionary{};
            for (unsigned i = 0; members.ok && i < members.count; ++i) {
                const auto member = f.Value(members, i);
                constexpr std::uint32_t MeshVisibility = 0x01000000;
                if (!member || !f.Fits(member, 36) || f.Word(member) != MeshVisibility || f.Word(member + 16) != 7 || f.Word(member + 28) < meshes) continue;
                std::memset(data + member + 28, 0, 4);
                ++changed;
            }
        }
    }
    return changed;
}
} // namespace gohan::game::item_model
