#include "menu/notice.hpp"
#include "core/request.hpp"
#include "core/format.hpp"

namespace gohan::menu {
namespace { core::Request<Notice> pending_notice; }
bool PostNotice(const Notice &notice) { return pending_notice.TrySubmit(notice); }
bool TakeNotice(Notice &notice) { return pending_notice.TryTake(notice); }
namespace {
// UTF-8 の字の途中で切らずに写す（入らない分は捨てる）。
void CopyText(char (&out)[core::limits::MenuText], const char *text) {
    std::size_t n = 0;
    while (text && text[n] && n + 1 < sizeof(out)) ++n;
    if (text && text[n]) while (n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;
    for (std::size_t i = 0; i < n; ++i) out[i] = text[i];
    out[n] = '\0';
}
} // namespace
bool PostText(const char *title, const char *message, bool red) {
    Notice n{};
    CopyText(n.title, title);
    CopyText(n.message, message);
    n.red = red;
    return PostNotice(n);
}
namespace {
void Fill(Notice &notice, const char *title, bool red) {
    core::TextWriter(notice.title, sizeof(notice.title)).Append(title);
    notice.message[0] = '\0';
    notice.red = red;
}
} // namespace

const char *FailureText(Result result) {
    switch (result) {
    case Result::Ok: return "";
    case Result::NotReady: return "ゲームの準備ができていません。";
    case Result::Unsupported: return "対応していないゲームの版です。";
    case Result::Busy: return "処理中です。しばらくしてからもう一度お試しください。";
    case Result::Failed:
    case Result::Told: break;
    }
    return "実行できませんでした。";
}

void NoticeItemAction(Notice &notice, const char *action, const char *label) {
    Fill(notice, action, false);
    core::TextWriter(notice.message, sizeof(notice.message)).Append(label);
}

void NoticeEraseAll(Notice &notice) {
    Fill(notice, "保存を全て消す", false);
    core::TextWriter(notice.message, sizeof(notice.message)).Append("全て最初に戻しました");
}

void NoticeRestored(Notice &notice) {
    Fill(notice, "前回の状態", false);
    core::TextWriter(notice.message, sizeof(notice.message)).Append("メニューを読み込みました");
}

void NoticeRestoreFailed(Notice &notice, unsigned failed) {
    Fill(notice, "前回の状態", true);
    core::TextWriter(notice.message, sizeof(notice.message)).Unsigned(failed).Append(" 件は失敗");
}

void NoticeEffect(Notice &notice, const char *label, bool on) {
    Fill(notice, label, !on);
    core::TextWriter(notice.message, sizeof(notice.message)).Append(label).Append(on ? "を有効にしました" : "を無効にしました");
}

void NoticeStopped(Notice &notice, const char *label, const char *why, bool kept) {
    Fill(notice, label, true);
    core::TextWriter(notice.message, sizeof(notice.message)).Append(why ? why : "続けられなくなったので").Append("「").Append(label)
        .Append(kept ? "」を中断しました" : "」をOFFにしました");
}

void NoticeExecuted(Notice &notice, const char *label) {
    Fill(notice, "ACTION", false);
    core::TextWriter(notice.message, sizeof(notice.message)).Append(label).Append("を実行しました");
}

void NoticeFailed(Notice &notice, const char *label, Result result) {
    Fill(notice, label, true);
    core::TextWriter(notice.message, sizeof(notice.message)).Append(FailureText(result));
}

void NoticeHoldCancelled(Notice &notice, bool apply) {
    Fill(notice, "HOLD", false);
    core::TextWriter(notice.message, sizeof(notice.message))
        .Append(apply ? "全適用をキャンセルしました" : "全戻しをキャンセルしました");
}

void NoticeHotkeyConflict(Notice &notice, const char *label, const char *other) {
    Fill(notice, label, true);
    core::TextWriter(notice.message, sizeof(notice.message)).Append("そのホットキーは").Append(other).Append("で使われています");
}
} // namespace gohan::menu
