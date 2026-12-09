#include "ui/renderer/internal.hpp"
#ifdef __3DS__
#include "font_atlas.hpp"
#else
// PC ではゲームの書体を借りられないので、名前の字を美咲ゴシック第2 で描く代役を使う。
#include "font_atlas_standin.hpp"
#endif
#include "ui_atlas.hpp"
#include "ui_values.hpp"
#include <iterator>

namespace gohan::ui::renderer {
static_assert(std::size(ui_data::Atlas) == core::design::ca2::Atlas::Bytes);
static_assert(std::size(ui_data::Atlas) + std::size(ui_data::DashH) + std::size(ui_data::DashV) ==
              core::limits::RendererUiTextureBytes);
static_assert(std::size(font_data::Atlas) == core::limits::RendererFontTextureBytes);
static_assert(core::limits::RendererTextureBytes + core::limits::RendererGameAllocationSlack <=
              core::limits::RendererResidentHeapLimit);
const game::lyt::FontResource &Fonts() {
    static const game::lyt::TextureResource textures[] = {
        {ui_data::Atlas, std::size(ui_data::Atlas), core::design::ca2::Atlas::Size[0], core::design::ca2::Atlas::Size[1]},
        {ui_data::DashH, std::size(ui_data::DashH), core::design::ca2::Part::Dash[0], core::design::ca2::Part::Dash[1]},
        {ui_data::DashV, std::size(ui_data::DashV), core::design::ca2::Part::Dash[1], core::design::ca2::Part::Dash[0]},
        TitleBackgroundImage(0), TitleBackgroundImage(1), TitleBackgroundImage(2),
        TitleBackgroundImage(3),
        TitleBackgroundImage(4),
        TitleBackgroundImage(5),
        TitleBackgroundImage(6),
        TitleBackgroundImage(7),
        TitleBackgroundImage(8),
        TitleBackgroundImage(9),
        TitleBackgroundImage(10),
        TitleBackgroundImage(11),
        TitleBackgroundImage(12),
    };
    static const game::lyt::FontResource resource{
        font_data::Atlas, std::size(font_data::Atlas), font_data::Widths,
        std::size(font_data::Widths) / 3,
        font_data::MainMap, std::size(font_data::MainMap) / 2,
        font_data::NumericMap, std::size(font_data::NumericMap) / 2,
        font_data::SheetWidth, font_data::SheetHeight, font_data::CellWidth, font_data::CellHeight,
        font_data::Columns, font_data::SolidIndex, textures,
        std::size(textures)};
    static_assert(std::size(textures) == static_cast<unsigned>(Texture::Count));
    return resource;
}

namespace detail {
int FindGlyph(char16_t code, Font font) {
    const auto &resource = Fonts();
    const auto *map = font == Font::Numeric ? resource.numericMap : resource.mainMap;
    std::size_t low = 0;
    std::size_t high = font == Font::Numeric ? resource.numericCount : resource.mainCount;
    while (low < high) {
        const auto mid = low + (high - low) / 2;
        if (map[mid * 2] == code)
            return map[mid * 2 + 1];
        if (map[mid * 2] < code)
            low = mid + 1;
        else
            high = mid;
    }
    return -1;
}
int Advance(char16_t code, Font font) {
    const auto glyph = FindGlyph(code, font);
    return glyph < 0 ? 0 : Fonts().widths[glyph * 3 + 2];
}
} // namespace detail
} // namespace gohan::ui::renderer
