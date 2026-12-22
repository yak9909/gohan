#include "features/pocket_items/pocket_items.hpp"
#include "game/pocket_items.hpp"
#include "game/item_names.hpp"
#include "game/hook_batch.hpp"
#include "core/frame.hpp"
#include "core/format.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"

namespace gohan::features::pocket_items {
namespace {
// 知らせ（1 枠の受け渡しが空くまで持つ）。failure があれば失敗の理由、無ければ入れた枠の番号。
struct Report { menu::u16 id; int slot; const char *failure; };
Report pending[core::limits::Jobs];
std::size_t count = 0;
void Poll() {
    auto &names = game::items::SharedNames();
    if (!count) return;
    const auto &report = pending[0];
    if (!report.failure && !names.Settled()) return; // 名前を付けるので、名前表を読み終えてから
    {
        char name[64] = "";
        if (!report.failure) names.NameUtf8(report.id, name, sizeof(name));
        menu::Notice notice{};
        core::TextWriter(notice.title, sizeof(notice.title)).Append("ポケットアイテム");
        core::TextWriter message(notice.message, sizeof(notice.message));
        message.Append("0x").Unsigned(report.id, 16, 4);
        if (report.failure) message.Append(": ").Append(report.failure);
        else {
            if (*name) message.Append(" ").Append(name).Append(" ");
            message.Append("をスロット ").Unsigned(unsigned(report.slot)).Append(" に入れました");
        }
        notice.red = report.failure != nullptr;
        if (!menu::PostNotice(notice)) return;
    }
    for (std::size_t i = 1; i < count; ++i) pending[i - 1] = pending[i];
    --count;
}
const char *FailureText(menu::u16 id, game::Result result) {
    if (id == game::items::EmptyPocketItem) return "空のアイテム（0x7FFE）は入れられません";
    switch (result) {
    case game::Result::NotReady: return "プレイヤーのデータを読めません";
    case game::Result::Unsupported: return "対応していない版です";
    default: return "持ち物に空きがありません";
    }
}
menu::Result Run(menu::u32 input) {
    if (input > 0x7FFF) return menu::Result::Failed;
    if (count == std::size(pending)) return menu::Result::Busy;
    const auto id = static_cast<menu::u16>(input);
    int slot = -1;
    const auto result = game::items::AddPocket(id, &slot);
    const bool ok = result == game::Result::Ok;
    pending[count++] = {id, slot, ok ? nullptr : FailureText(id, result)};
    if (ok) game::items::SharedNames().Request();
    Poll();
    return ok ? menu::Result::Ok : menu::Result::Told;
}
bool Wire() {
    if (!game::items::WirePocket()) return false;
    const auto change = core::frame::Global().Add(Poll, 40);
    if (change.result != core::frame::Result::Queued && change.result != core::frame::Result::Unchanged) {
        game::items::ShutdownPocket(); return false;
    }
    return true;
}
void Shutdown() { game::PausedGame pause; count = 0; core::frame::Global().Remove(Poll); game::items::ShutdownPocket(); }
const core::Feature feature{"pocket_items", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {GOHAN_ITEM(menu::MenuId::ItemsPocket, menu::Trigger{.run_with = Run})};
}
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
}
