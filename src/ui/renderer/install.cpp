#include "ui/renderer/renderer.hpp"
#include "core/frame.hpp"
#include "ui/renderer/selection_frames.hpp"
#include "core/mailbox.hpp"
#include "game/lyt/renderer.hpp"
#include "game/frame_timing.hpp"
#include "ui/renderer/drawing_mailbox.hpp"
#include <cstdio>
#ifdef __3DS__
#include <3ds.h>
#endif

namespace gohan::ui::renderer {
namespace {
constexpr unsigned ClientCount = static_cast<unsigned>(Client::Count);
// 終了のとき、ゲームの描画スレッドが排出を終えるのを待つ上限（ミリ秒）。
constexpr unsigned ShutdownWaitMs = 2000;
constexpr unsigned ShutdownPollMs = 10;

core::Mailbox<bool> requests[ClientCount];
detail::DrawingMailbox<game::lyt::TopCommands> topFrame;
detail::DrawingMailbox<game::lyt::BottomCommands> bottomFrame;
core::Mailbox<Status> published;
core::Mailbox<game::lyt::BackgroundAllocation> publishedBackground;
core::Mailbox<game::lyt::RendererMemory> publishedMemory;
core::Mailbox<detail::SelectionTiming> publishedTiming;
game::lyt::BackgroundAllocation backgroundAllocation;
// 以下はゲームの描画スレッド（毎フレームの処理）だけが触る。
bool wanted[ClientCount];
std::uint32_t requestGeneration[ClientCount], frameGeneration[2];
Drawing drawing;
Status state = Status::Stopped;
// 取り外しの排出が終わったあとの状態。
Status afterStop = Status::Stopped;
std::uint32_t animationFrame = 0;
// 背景の準備が済んだのを見たか。済むまでは導入せず、済んだフレームで要求があれば導入する。
bool backgroundSeen = false;

#ifdef __3DS__
// 背景の準備（ROM の読み込みと数秒の合成）は、ゲームのどのスレッドより低い優先度で、
// ゲームと同じコアの空き時間に行う。CTRPF のメインのスレッド（0x19）で行うと、
// 起動直後のロード中にゲームのスレッドを押しのけ、コマ落ちと止まりが出る。
constexpr int PreparePriority = 0x3F;
constexpr std::size_t PrepareStack = 0x8000;
// 終了の時、準備のスレッドを待つ上限（ナノ秒）。
constexpr u64 PrepareJoinNs = 2000000000ull;
Thread prepareThread = nullptr;
#endif

Status Convert(game::lyt::InstallResult result) {
    using game::lyt::InstallResult;
    switch (result) {
    case InstallResult::Ready: return Status::Ready;
    case InstallResult::WrongTitle: return Status::WrongTitle;
    case InstallResult::Unreadable: return Status::Unreadable;
    case InstallResult::Mismatch: return Status::Mismatch;
    case InstallResult::MissingBindings: return Status::MissingBindings;
    case InstallResult::ResourceFailed: return Status::ResourceFailed;
    }
    return Status::MissingBindings;
}

bool AnyWanted() {
    for (const bool value : wanted)
        if (value)
            return true;
    return false;
}

void BeginStop(Status then) {
    state = Status::Stopping;
    afterStop = then;
}

void FrameStep() {
    const game::frame_timing::Scope watch(game::frame_timing::Stage::Renderer);
    bool changed = false;
    for (unsigned i = 0; i < ClientCount; ++i) {
        bool value = false;
        if (requests[i].ReadIfNew(value, requestGeneration[i]) == core::MailRead::Updated) {
            wanted[i] = value;
            changed = true;
        }
    }
    if (!backgroundSeen && TitleBackgroundPrepared()) {
        backgroundSeen = true;
        changed = true;
    }
    // 排出中は毎フレーム呼ぶ。済んだら、まだ誰かが求めていて失敗でなければ導入し直す。
    if (state == Status::Stopping && game::lyt::DetachRenderer()) {
        state = afterStop;
        if (state == Status::Stopped && AnyWanted())
            state = Convert(game::lyt::InstallRenderer(Fonts(), &backgroundAllocation));
    } else if (state != Status::Stopping && changed) {
        if (!AnyWanted()) {
            if (state == Status::Ready)
                BeginStop(Status::Stopped);
            else
                state = Status::Stopped;
        } else if (!backgroundSeen) {
            state = Status::Waiting;
        } else if (state != Status::Ready) {
            state = Convert(game::lyt::InstallRenderer(Fonts(), &backgroundAllocation));
        }
    }
    if (topFrame.ReadIfNew(drawing.top, frameGeneration[0]) == core::MailRead::Updated)
        ++drawing.revisions[0];
    if (bottomFrame.ReadIfNew(drawing.bottom, frameGeneration[1]) == core::MailRead::Updated)
        ++drawing.revisions[1];
    if (state == Status::Ready) StepTitleAnimation(animationFrame, drawing);
    ++animationFrame;
    if (state == Status::Ready) {
        const game::frame_timing::Scope present_watch(game::frame_timing::Stage::Present);
        if (!game::lyt::Present(drawing)) BeginStop(Status::PresentFailed);
    }
    if (changed || animationFrame % core::limits::RendererHeapSampleFrames == 0 || state == Status::Stopping) {
        const auto memory = game::lyt::ReadRendererMemory();
        publishedMemory.TryPublish(memory);
        publishedTiming.TryPublish(detail::ReadSelectionTiming());
        backgroundAllocation = memory.background;
    }
    published.TryPublish(state);
    publishedBackground.TryPublish(backgroundAllocation);
}

bool Wire() {
    // 毎フレームの処理を先に登録する。導入は背景の準備が済むまで待つ（FrameStep）。
    const auto change = core::frame::Global().Add(FrameStep, 100);
    if (change.result != core::frame::Result::Queued &&
        change.result != core::frame::Result::Unchanged)
        return false;
    published.TryPublish(Status::Waiting);
#ifdef __3DS__
    // 優先度は低いが、作れなかった時は従来どおりこのスレッドで準備する。
    prepareThread = threadCreate([](void *) { PrepareTitleBackground(); }, nullptr, PrepareStack,
                                 PreparePriority, -2, false);
    if (!prepareThread) PrepareTitleBackground();
#else
    PrepareTitleBackground();
#endif
    return true;
}

// ゲームの毎フレームのフックを止める前に、資源を排出して返す。
// そのため、この機能の終了の段は「ゲームのフック」とし、フックの機能より後に登録する。
void Shutdown() {
    // 停止要求はMailboxで渡す。帯の更新もFrameStepのReady判定だけで制御する。
    for (unsigned i = 0; i < ClientCount; ++i)
        for (unsigned tries = 0; tries < 100 && !requests[i].TryPublish(false); ++tries)
            game::lyt::WaitMilliseconds(1);
    // 描画スレッドが動いている間だけ待つ。導入していなければ状態は動かない。
    Status last = Status::Waiting;
    std::uint32_t generation = 0;
    for (unsigned waited = 0; waited <= ShutdownWaitMs; waited += ShutdownPollMs) {
        published.ReadIfNew(last, generation);
        if (last != Status::Ready && last != Status::Stopping)
            break;
        game::lyt::WaitMilliseconds(ShutdownPollMs);
    }
    core::frame::Global().Remove(FrameStep);
    published.TryPublish(Status::Stopped);
#ifdef __3DS__
    // 準備の途中なら上限まで待つ。終わらなければ、使っている領域ごと残す（解放しない）。
    if (prepareThread && R_SUCCEEDED(threadJoin(prepareThread, PrepareJoinNs))) {
        threadFree(prepareThread);
        prepareThread = nullptr;
    }
#endif
}
const core::Feature feature{"ui.renderer", Wire, Shutdown, core::ShutdownStage::GameHooks};
} // namespace

bool SetEnabled(bool enabled) { return SetEnabled(Client::Default, enabled); }
bool SetEnabled(Client client, bool enabled) {
    return requests[static_cast<unsigned>(client)].TryPublish(enabled);
}
bool Commit(const Canvas &canvas) { return Commit(canvas, canvas.CurrentScreen()); }
bool Commit(const Canvas &canvas, Screen screen) {
    if (!canvas.Began() || canvas.CurrentScreen() != screen) return false;
    const game::frame_timing::Scope watch(game::frame_timing::Stage::Commit);
    return screen == Screen::Bottom ? bottomFrame.TryPublish(canvas.View()) : topFrame.TryPublish(canvas.View());
}
Status ReadStatus() {
    // 読み手はメニューのスレッド一つだけ。
    static Status last = Status::Stopped;
    static std::uint32_t generation = 0;
    published.ReadIfNew(last, generation);
    return last;
}
const char *BackgroundAllocationStatusText() {
    static game::lyt::BackgroundAllocation last;
    static std::uint32_t generation = 0;
    static char text[384];
    publishedBackground.ReadIfNew(last, generation);
    using game::lyt::BackgroundResult;
    const char *result = "未試行";
    switch (last.result) {
    case BackgroundResult::NotAttempted: break;
    case BackgroundResult::Ready: result = "成功"; break;
    case BackgroundResult::HeapUnavailable: result = "ヒープを確認できない"; break;
    case BackgroundResult::InsufficientSpace: result = "常駐画像を確保できる空きがない"; break;
    case BackgroundResult::AllocateFailed: result = "失敗"; break;
    case BackgroundResult::FlushFailed: result = "書き出し失敗"; break;
    case BackgroundResult::BlockTooSmall: result = "連続した空き不足"; break;
    case BackgroundResult::BudgetExceeded: result = "常駐の予算超過"; break;
    }
    if (last.measured)
        std::snprintf(text, sizeof(text), "全画像の常駐: %s\n確保前の空き: 合計 %u / 最大の続き %u バイト",
                      result, last.freeBytes, last.largestBlock);
    else
        std::snprintf(text, sizeof(text), "全画像の常駐: %s\n確保前の空き: 未計測", result);
    return text;
}
const char *MemoryStatusText() {
    static game::lyt::RendererMemory last;
    static std::uint32_t generation = 0;
    static char text[1280];
    publishedMemory.ReadIfNew(last, generation);
    static detail::SelectionTiming timing;
    static std::uint32_t timingGeneration = 0;
    publishedTiming.ReadIfNew(timing, timingGeneration);
    const auto &a = last.before, &b = last.after, &c = last.current;
    std::snprintf(text, sizeof(text),
                  "描画資源のヒープ（バイト）\n確保直前: 合計 %u / 最大 %u %s\n確保直後: 合計 %u / 最大 %u %s\n現在: 合計 %u / 最大 %u %s\n字形 %u / UI（破線込み）%u / 窓 %u\n帯 %u（%u 面 × %u）\n常駐: 画像 %u / 管理分込み上限 %u / 予算 %u\nCPU用: プラグインのヒープ %u / 帯の%uコマ（常駐）%u\n別の描画命令用ヒープ: 記録列等 %u\n帯: 導入時の合成 %u us（%u コマ・プラグイン）\n帯の毎フレーム（ゲーム・コピー＋書き出し）us: 今 %u / 平均 %u / 最大 %u / 標本 %u\n面を更新できなかった回数 %u\n現在値は約30フレームごとに更新",
                  a.freeBytes, a.largestBlock, a.measured ? "" : "未計測",
                  b.freeBytes, b.largestBlock, b.measured ? "" : "未計測",
                  c.freeBytes, c.largestBlock, c.measured ? "" : "未計測",
                  last.fontBytes, last.uiBytes, last.windowBytes, last.selectionBytes,
                  core::limits::RendererSelectionSurfaces, unsigned(core::limits::RendererSelectionSurfaceBytes),
                  last.gameBytes, last.gameUpperBytes, core::limits::RendererResidentHeapLimit,
                  last.pluginBytes, core::limits::RendererSelectionPhases,
                  unsigned(core::limits::RendererSelectionCacheBytes), last.commandBytes,
                  timing.prepareMicros, core::limits::RendererSelectionPhases, timing.lastMicros,
                  timing.samples ? unsigned(timing.totalMicros / timing.samples) : 0,
                  timing.maxMicros, timing.samples, timing.unavailable);
    return text;
}
const char *StatusText() {
    switch (ReadStatus()) {
    case Status::Stopped: return "描画: 停止";
    case Status::Waiting: return "描画: 毎フレームの要求待ち";
    case Status::Ready: return "描画: 導入済み";
    case Status::WrongTitle: return "描画: 対応するタイトルではありません";
    case Status::Unreadable: return "描画: 照合するメモリを読めません";
    case Status::Mismatch: return "描画: 照合不一致のため導入しません";
    case Status::MissingBindings: return "描画: 必要なゲームの欄が使えないため導入しません";
    case Status::PresentFailed: return "描画: 確定できませんでした";
    case Status::ResourceFailed: return "描画: ゲームの資源を確保できないため導入しません";
    case Status::Stopping: return "描画: 取り外し中";
    }
    return "描画: 不明";
}
const core::Feature &RendererFeature() { return feature; }
} // namespace gohan::ui::renderer
