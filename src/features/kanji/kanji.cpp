#include "features/kanji/kanji.hpp"
#include "features/kanji/ime.hpp"
#include "game/kanji_service.hpp"
#include "menu_ids.hpp"
#ifdef GOHAN_DEV
#include "core/format.hpp"
#include "core/frame.hpp"
#include "core/utf.hpp"
#include "menu/notice.hpp"
#endif

namespace gohan::features::kanji {
namespace {
#ifdef GOHAN_DEV
// 実行するたびに、用意＋短い読み → 長い読み → 領域の返却、と進む。
constexpr std::u16string_view Samples[] = {u"かんじ", u"わたしはねこがすきです"};
unsigned step = 0;
bool waiting = false; // この項目が頼んだ仕事だけを受け取る（結果は 1 回しか受け取れない）
void Frame() {
    if (ime::Enabled()) { waiting = false; step = 0; return; }
    game::kanji::Report report;
    if (!waiting || !game::kanji::Poll(report)) return;
    waiting = false;
    char text[core::limits::MenuText];
    core::TextWriter out(text, sizeof(text));
    const auto *result = game::kanji::Candidates();
    if (!result) {
        out.Append("失敗 ").Unsigned(static_cast<std::uint32_t>(report.failure));
        if (report.measured)
            out.Append(" 空き/最大 ").Unsigned(report.free_kib).Append("/").Unsigned(report.largest_kib).Append(" KiB");
        menu::PostText("漢字変換", text, true);
        step = 0;
        return;
    }
    out.Append("用意 ").Unsigned(report.prepare_ms).Append(" 変換 ").Unsigned(report.convert_ms).Append(" ms / ")
        .Unsigned(result->count).Append(result->complete ? "件 " : "件以上 ");
    // 用意あり: 全ヒープの空きと最大塊を確保前後で示す。再変換時は辞書とスタック使用量を表示。
    if (report.measured) {
        out.Append(" 空き/最大 ").Unsigned(report.free_kib).Append("/").Unsigned(report.largest_kib)
            .Append("→").Unsigned(report.after_free_kib).Append("/").Unsigned(report.after_largest_kib).Append(" KiB");
    } else {
        out.Append(" じしょ ").Unsigned(report.usage.dictionary_bytes / 1024).Append(" KiB / スタック ")
            .Unsigned(report.usage.stack_peak_bytes).Append(" B");
    }
    if (result->count && !report.measured) {
        char first[64];
        core::ToUtf8({result->text[0], result->lengths[0]}, first, sizeof(first));
        out.Append(first);
    }
    menu::PostText("漢字変換", text);
}
menu::Result Run() {
    if (ime::Enabled()) {
        menu::PostText("漢字変換", "漢字変換をOFFにしてから試します", true);
        return menu::Result::Ok;
    }
    if (step == std::size(Samples)) {
        if (!game::kanji::Release()) return menu::Result::Busy;
        step = 0;
        menu::PostText("漢字変換", "領域を返しました");
        return menu::Result::Ok;
    }
    if (!game::kanji::Request(Samples[step])) return menu::Result::Busy;
    ++step;
    waiting = true;
    return menu::Result::Ok;
}
#endif
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::GameKeyboardKanji, menu::Hold{.step_with = ime::Seen}),
    GOHAN_ITEM(menu::MenuId::GameKeyboardComposition, menu::Hold{.step_with = ime::SeenComposition}),
#ifdef GOHAN_DEV
    GOHAN_ITEM(menu::MenuId::DevKanji, menu::Trigger{.run = Run}),
#endif
};
bool Wire() {
    if (!game::kanji::Wire()) return false;
    bool added = ime::Wire();
#ifdef GOHAN_DEV
    if (added) {
        const auto change = core::frame::Global().Add(Frame);
        added = change.result == core::frame::Result::Queued || change.result == core::frame::Result::Unchanged;
        if (!added) ime::Shutdown();
    }
#endif
    if (!added) game::kanji::Shutdown();
    return added;
}
void Shutdown() {
#ifdef GOHAN_DEV
    core::frame::Global().Remove(Frame);
#endif
    ime::Shutdown();
    game::kanji::Shutdown();
}
const core::Feature feature{"kanji", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() {
    return bindings;
}
} // namespace gohan::features::kanji
