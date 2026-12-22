#include "features/kanji/kanji.hpp"
#include "game/kanji_service.hpp"
#ifdef GOHAN_DEV
#include "core/format.hpp"
#include "core/frame.hpp"
#include "core/utf.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#endif

namespace gohan::features::kanji {
namespace {
#ifdef GOHAN_DEV
// 実行するたびに、用意＋短い読み → 長い読み → 領域の返却、と進む。
constexpr std::u16string_view Samples[] = {u"かんじ", u"わたしはねこがすきです"};
unsigned step = 0;
void Frame() {
    game::kanji::Report report;
    if (!game::kanji::Poll(report)) return;
    char text[core::limits::MenuText];
    core::TextWriter out(text, sizeof(text));
    const auto *result = game::kanji::Candidates();
    if (!result) {
        out.Append("失敗 ").Unsigned(static_cast<std::uint32_t>(report.failure));
        menu::PostText("漢字変換", text, true);
        step = 0;
        return;
    }
    out.Append("用意 ").Unsigned(report.prepare_ms).Append(" 変換 ").Unsigned(report.convert_ms).Append(" ms / ")
        .Unsigned(result->count).Append(result->complete ? "件 " : "件以上 ");
    if (result->count) {
        char first[64];
        core::ToUtf8({result->text[0], result->lengths[0]}, first, sizeof(first));
        out.Append(first);
    }
    menu::PostText("漢字変換", text);
}
menu::Result Run() {
    if (step == std::size(Samples)) {
        if (!game::kanji::Release()) return menu::Result::Busy;
        step = 0;
        menu::PostText("漢字変換", "領域を返しました");
        return menu::Result::Ok;
    }
    if (!game::kanji::Request(Samples[step])) return menu::Result::Busy;
    ++step;
    return menu::Result::Ok;
}
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::DevKanji, menu::Trigger{.run = Run})};
#endif
bool Wire() {
    if (!game::kanji::Wire()) return false;
#ifdef GOHAN_DEV
    const auto change = core::frame::Global().Add(Frame);
    if (change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged) return true;
    game::kanji::Shutdown();
    return false;
#else
    return true;
#endif
}
void Shutdown() {
#ifdef GOHAN_DEV
    core::frame::Global().Remove(Frame);
#endif
    game::kanji::Shutdown();
}
const core::Feature feature{"kanji", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() {
#ifdef GOHAN_DEV
    return bindings;
#else
    return {};
#endif
}
} // namespace gohan::features::kanji
