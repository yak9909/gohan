#include "ui/renderer/internal.hpp"
#include <iterator>

namespace gohan::ui::renderer {
namespace {
constexpr const auto &Capacities = core::limits::RendererSlotChars;
static_assert(std::size(Capacities) == core::limits::RendererTexts);
constexpr std::size_t Estimate(bool text, std::size_t characters) {
    return text ? 552 + 48 * characters : 204;
}
} // namespace

int Canvas::FindSlot(std::size_t length) const {
    bool used[core::limits::RendererTexts]{};
    for (std::size_t i = 0; i < header_->count; ++i)
        if (commands_[i].kind == game::lyt::Kind::Text && commands_[i].slot < std::size(used))
            used[commands_[i].slot] = true;
    for (unsigned slot = 0; slot < std::size(Capacities); ++slot) {
        if (static_cast<std::size_t>(Capacities[slot]) < length)
            continue;
        if (!used[slot])
            return static_cast<int>(slot);
    }
    return -1;
}

Result Canvas::Reserve(bool text, std::size_t characters) const {
    if (!header_)
        return Result::Invalid;
    const auto &drawing = *header_;
    if (drawing.count >= capacity_ ||
        (text ? drawing.texts == core::limits::RendererTexts :
                drawing.rectangles == drawing.pictureLimit))
        return Result::Full;
    constexpr auto limit = core::limits::RendererRecordBytes *
                           core::limits::RendererRecordPercent / 100;
    if (drawing.estimatedBytes + Estimate(text, characters) > limit)
        return Result::Budget;
    return Result::Added;
}

game::lyt::Command *Canvas::Next() { return &commands_[header_->count]; }

void Canvas::Account(bool text, std::size_t characters) {
    auto &drawing = *header_;
    ++drawing.count;
    if (text)
        ++drawing.texts;
    else
        ++drawing.rectangles;
    drawing.characters += characters;
    drawing.estimatedBytes += Estimate(text, characters);
}
} // namespace gohan::ui::renderer
