#include "features/menu_screen/desktop_session.hpp"
#include "features/menu_screen/canvas_surface.hpp"
#include "menu/desktop_paint.hpp"
#include "ui/sfx/sfx.hpp"
#include <algorithm>
#include <cstdlib>

namespace gohan::features::menu_screen {
namespace {
namespace desk = menu::desktop;
namespace renderer = ui::renderer;
namespace block = core::input_block;
using menu::u16;

// root の窓の場所（エンジンの根は kNoItem なので、窓の状態では別の値で表す）。
constexpr u16 kRootFolder = 0xFFFE;
constexpr std::size_t kChildren = 64;
constexpr menu::u32 kTaskTarget = 1u << 31; // タスクバーの物の印（窓の中の物と重ならない）
constexpr menu::u32 kGapTarget = 0xFFEu;     // 窓の中の項目の間の隙間（項目の番号 + 1 は 0xFFE に届かない）

// 十字のスクロールの速さ（画素/ミリ秒）。押し始めは遅く、kScrollRampMs かけて速くする。
constexpr float kScrollSlow = 0.08f, kScrollFast = 0.32f;
constexpr std::uint32_t kScrollRampMs = 600, kScrollMaxStepMs = 100;
// ホイールの 1 刻みの画素（行の送り 16 の半分ほど）と、タップの「離す」音を「押す」音から遅らせる時間。
constexpr int kWheelTickPx = 9;
constexpr std::uint32_t kTapUpDelayMs = 55;
constexpr std::uint32_t kTipDelayMs = 500; // 説明の吹き出しが出るまでカーソルを止める時間

const menu::Engine *folder_engine = nullptr; // Restore の検査だけが使う
bool FolderOk(u16 place) {
    if (place == kRootFolder) return true;
    if (!folder_engine || place >= folder_engine->Count()) return false;
    return folder_engine->Def(place).control == menu::Control::Folder && !folder_engine->Hidden(place);
}
} // namespace

void DesktopSession::Open(menu::Engine &engine, u16 held, std::uint32_t now) {
    folder_engine = &engine;
    engine.OpenHosted(now); // 決定・確認・入力の枠をデスクトップから使う（ゲームの値もここで読む）
    closing_ = false;
    desktop_ = desk::Desktop{};
    if (!has_kept_ || !desktop_.Restore(kept_, FolderOk, kRootFolder) || !desktop_.Count())
        desktop_.Open(kRootFolder, desk::kRootRect);
    pointer_.Reset(200, 120);
    // (x, y) の物: 窓の中なら {窓, フォルダ, 項目}（戻るボタンは専用の値）、タスクバーならボタン。無ければ 0。
    // 押した物と離した物が同じ時だけクリックになる（押している間に戻る・スクロール・別の項目へ動いたら違う物）。
    pointer_.SetTargetResolver([](void *context, const desk::Hit &hit, int x, int y) -> menu::u32 {
        auto &self = *static_cast<DesktopSession *>(context);
        if (hit.part == desk::Part::Background) {
            const desk::TaskButton *b = y >= desk::kTaskbar.y ? self.taskbar_.At(x, y) : nullptr;
            return y < desk::kTaskbar.y ? 0u : b ? kTaskTarget | (b->id + 1u) : kTaskTarget; // 空いた所も 1 つの物
        }
        const desk::Window *w = self.desktop_.Find(hit.id);
        if (hit.part != desk::Part::Content || !w || !folder_engine) return 0;
        const menu::u32 base = menu::u32(w->id) << 24 | menu::u32(w->place.folder & 0xFFFu) << 12;
        if (desk::BackAt(*w, x, y)) return base | 0xFFFu;
        const int at = desk::ItemAt(*w, w->place.folder == kRootFolder, x, y);
        u16 items[kChildren];
        const auto n = desk::FolderChildren(*folder_engine, w->place.folder, kRootFolder, items, kChildren);
        if (at < 0 || static_cast<std::size_t>(at) >= n) {
            // 項目と項目の間の隙間は、つかめない所（押して離しても何も起きない物）。それ以外の空きはつかめる。
            const bool gap = desk::InItemArea(*w, w->place.folder == kRootFolder, x, y, static_cast<int>(n));
            return gap ? base | kGapTarget : 0;
        }
        return base | ((items[at] + 1u) & 0xFFFu);
    }, this);
    touch_armed_ = false;
    prev_held_ = held; // 開いた時に押されていたボタン（一覧を閉じた SELECT など）は、離すまで使わない
    ignored_held_ = held;
    scroll_dir_ = 0;
    scroll_frac_ = 0;
    taskbar_ = {};
    active_ = true;
}

void DesktopSession::StepScroll(std::uint32_t now, int dir, u16 target, const menu::Engine &engine) {
    const std::uint32_t dt = std::min(now - last_now_, kScrollMaxStepMs);
    last_now_ = now;
    if (dir != scroll_dir_) { // 押し始め・向きの切り替え
        scroll_dir_ = dir;
        scroll_start_ = now;
        scroll_frac_ = dir ? 1.0f : 0.0f; // 押した瞬間から 1 画素動かす
        wheel_started_ = false;
        wheel_px_ = 0;
    }
    const desk::Window *w = dir ? desktop_.Find(target) : nullptr;
    if (!w) return;
    const float ramp = std::min(1.0f, static_cast<float>(now - scroll_start_) / kScrollRampMs);
    scroll_frac_ += (kScrollSlow + (kScrollFast - kScrollSlow) * ramp) * static_cast<float>(dt);
    const int step = static_cast<int>(scroll_frac_);
    scroll_frac_ -= static_cast<float>(step);
    u16 items[kChildren];
    const auto count = static_cast<int>(desk::FolderChildren(engine, w->place.folder, kRootFolder, items, kChildren));
    const int limit = desk::MaxScroll(*w, w->place.folder == kRootFolder, count);
    const int top = std::clamp(static_cast<int>(w->place.scroll) + dir * step, 0, limit);
    // ホイールの音: 押し始めに 1 回、以後は kWheelTickPx 画素動くごとに 1 刻み（端で止まったら鳴らさない）。
    if (dir && !wheel_started_) { wheel_px_ = kWheelTickPx; wheel_started_ = true; }
    wheel_px_ += std::abs(top - static_cast<int>(w->place.scroll));
    while (wheel_px_ >= kWheelTickPx) {
        ui::sfx::Play(ui::sfx::Sound::Wheel, 0.7f);
        wheel_px_ -= kWheelTickPx;
    }
    desktop_.SetScroll(w->id, static_cast<u16>(top));
}

void DesktopSession::Close() {
    kept_ = desktop_.Save(); // 起動中だけ保持する
    has_kept_ = true;
    active_ = false;
}

void DesktopSession::RunContext(const desk::ContextEntry &entry, menu::Engine &engine, std::uint32_t now) {
    const u16 item = context_.item;
    const desk::Window *w = desktop_.Find(context_.window);
    if (!entry.enabled || !w) return;
    switch (entry.command) {
    case desk::ContextCommand::Activate: engine.Activate(item, now); break;
    case desk::ContextCommand::Apply: engine.Commit(item, now); break;
    case desk::ContextCommand::Discard: engine.Discard(item); break;
    case desk::ContextCommand::EngineAction: engine.RunAction(item, entry.action, now); break;
    case desk::ContextCommand::Describe:
        tip_window_ = w->id; tip_item_ = item; tip_pinned_ = true;
        tip_x_ = pointer_.X(); tip_y_ = pointer_.Y();
        break;
    case desk::ContextCommand::Open: desktop_.Navigate(w->id, item); break;
    case desk::ContextCommand::OpenNew: {
        // 別ウィンドウ: 今の窓からずらして開く（上限なら開かない）。
        desk::Rect r = w->rect;
        r.x += desk::kNextOffset; r.y += desk::kNextOffset;
        desktop_.Open(item, r);
        break;
    }
    }
}

void DesktopSession::Click(const desk::PointerEvent &event, menu::Engine &engine, std::uint32_t now) {
    if (context_.open) {
        // メニューの行なら実行。外のクリック・右クリックは閉じるだけ（背面へ渡さない）。
        const int at = event.kind == desk::EventKind::Click ? context_.EntryAt(event.x, event.y) : -1;
        const desk::ContextEntry entry = at >= 0 ? context_.entries[at] : desk::ContextEntry{};
        const bool run = at >= 0 && entry.enabled;
        if (at >= 0 && !entry.enabled) return; // 灰色の行は押しても閉じない
        if (run) RunContext(entry, engine, now);
        context_.open = false;
        return;
    }
    if (event.kind == desk::EventKind::RightClick) {
        const desk::Window *w = desktop_.Find(event.hit.id);
        if (!w || event.hit.part != desk::Part::Content) return;
        const int at = desk::ItemAt(*w, w->place.folder == kRootFolder, event.x, event.y);
        u16 items[kChildren];
        const auto n = desk::FolderChildren(engine, w->place.folder, kRootFolder, items, kChildren);
        if (at < 0 || static_cast<std::size_t>(at) >= n) return;
        desk::BuildContext(context_, engine, w->id, items[at]);
        context_placed_ = false; // 大きさは描く時に測って置く
        context_x_ = event.x;
        context_y_ = event.y;
        context_fresh_ = true;
        tip_pinned_ = false;
        return;
    }
    if (event.kind == desk::EventKind::Click && event.hit.part == desk::Part::Background) {
        // タスクバー: 窓のボタンは前に出す。GOHAN と空いた所は root の窓を開く（上限なら前面の窓を root へ）。
        if (event.y < desk::kTaskbar.y) return;
        const desk::TaskButton *b = taskbar_.At(event.x, event.y);
        if (b && b->id) desktop_.Front(b->id);
        else if (!desktop_.Open(kRootFolder, desk::kRootRect)) desktop_.Navigate(desktop_.FrontId(), kRootFolder);
        return;
    }
    const desk::Window *w = desktop_.Find(event.hit.id);
    if (!w) return;
    if (event.kind == desk::EventKind::Close) {
        desktop_.Close(w->id);
        return;
    }
    if (event.kind != desk::EventKind::Click || event.hit.part != desk::Part::Content) return;
    if (desk::BackAt(*w, event.x, event.y)) {
        desktop_.Back(w->id);
        return;
    }
    const int at = desk::ItemAt(*w, w->place.folder == kRootFolder, event.x, event.y);
    if (at < 0) return;
    u16 items[kChildren];
    const auto n = desk::FolderChildren(engine, w->place.folder, kRootFolder, items, kChildren);
    if (static_cast<std::size_t>(at) >= n) return;
    const u16 item = items[at];
    const menu::Control control = engine.Def(item).control;
    if (control == menu::Control::Folder) desktop_.Navigate(w->id, item);
    // 通常の決定: 既存の規則で。数・選択・割り当ては入力の枠（シェル）が開く。
    else engine.Activate(item, now);
}

std::uint16_t DesktopSession::ModalButtons(std::uint16_t buttons, bool capturing) const {
    if (capturing) return buttons;
    namespace b = ui::input::button;
    // 左クリックのボタンは決定（A）、右クリックのボタンは取消（B）として渡す。
    std::uint16_t out = static_cast<std::uint16_t>(buttons & ~(left_buttons_ | right_buttons_));
    if (buttons & left_buttons_) out |= b::A;
    if (buttons & right_buttons_ & ~left_buttons_) out |= b::B;
    return out;
}

void DesktopSession::SetClickButtons(std::uint16_t left, std::uint16_t right) {
    // 何も選ばれていなければ既定（R・L）。左と同じボタンは左クリック。
    left_buttons_ = left ? left : ui::input::button::R;
    right_buttons_ = static_cast<std::uint16_t>((right ? right : ui::input::button::L) & ~left_buttons_);
}

// カーソルを止めて kTipDelayMs で、下の項目の説明を出す。動く・スクロール・メニューで消す。
void DesktopSession::StepTooltip(std::uint32_t now, const menu::Engine &engine) {
    const int x = pointer_.X(), y = pointer_.Y();
    const bool moved = x != tip_x_ || y != tip_y_;
    u16 window = 0, item = 0xFFFF;
    const auto hover = pointer_.Hover(desktop_);
    if (const desk::Window *w = hover.part == desk::Part::Content ? desktop_.Find(hover.id) : nullptr) {
        const int at = desk::ItemAt(*w, w->place.folder == kRootFolder, x, y);
        u16 items[kChildren];
        const auto n = desk::FolderChildren(engine, w->place.folder, kRootFolder, items, kChildren);
        if (at >= 0 && static_cast<std::size_t>(at) < n) { window = w->id; item = items[at]; }
    }
    // 出た説明は、カーソルがその項目の上にある間は動かしても出し続ける（2026-12-10 利用者の指示）。
    // 出る前（止めて待っている間）に動いたら、待ち直す。別の項目へ移ったら消して待ち直す。
    const bool shown = tip_pinned_ || now - tip_since_ >= kTipDelayMs;
    if (window != tip_window_ || item != tip_item_) {
        tip_pinned_ = false;
        tip_window_ = window;
        tip_item_ = item;
        tip_since_ = now;
    } else if (moved && !shown) {
        tip_since_ = now;
    }
    tip_x_ = x; tip_y_ = y;
}

const char *DesktopSession::Tooltip(std::uint32_t now, const menu::Engine &engine) const {
    if (modal_ || context_.open || tip_item_ >= engine.Count() || pointer_.Grabbing()) return nullptr;
    if (!tip_pinned_ && now - tip_since_ < kTipDelayMs) return nullptr;
    const char *desc = engine.Def(tip_item_).desc;
    return desc && *desc ? desc : nullptr;
}

bool DesktopSession::Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy, bool modal,
                          menu::Engine &engine) {
    folder_engine = &engine;
    now_ = now;
    if (!active_) {
        if (open_requested_ && !menu_busy) {
            open_requested_ = false;
            Open(engine, static_cast<u16>(pad.buttons), now);
        }
        return false;
    }
    const u16 pressed = static_cast<u16>(pad.buttons & ~prev_held_);
    prev_held_ = static_cast<u16>(pad.buttons);
    // 入力の枠・確認の間は、ボタンは枠が使う（SELECT でも閉じない）。カーソルは止め、閉じた後は押したままの物を離すまで使わない。
    modal_ = modal;
    if (modal) {
        context_.open = false;
        tip_pinned_ = false;
        ignored_held_ = static_cast<u16>(pad.buttons);
        touch_armed_ = false;
        ui::sfx::Slide(0, now);
        return false;
    }
    // SELECT で閉じる時の適用待ちの確認が済んだ: 適用したら閉じる（エンジンも閉じている）、取消なら開いたまま。
    if (closing_) {
        closing_ = false;
        if (!engine.Hosted()) { Close(); return true; }
    }
    if (select || (pressed & ui::input::button::Select)) {
        ui::sfx::Slide(0, now);
        // 適用待ちがあれば一覧を閉じる時と同じ確認を出す（出ている間は上の modal で待つ）。
        if (engine.CloseHosted(now)) { Close(); return true; }
        closing_ = true;
        ignored_held_ = static_cast<u16>(pad.buttons);
        return true;
    }
    if (!pad.touching) touch_armed_ = true;
    // 入力の窓（数値・選ぶ・確認）: 出ている間は窓にもメニューにも作用しない。下画面の数字のキーを出している間は、
    // 下画面のタッチはキーに使い、カーソルは動かさない。
    dialog_.Sync(engine);
    const bool dialog = dialog_.Active();
    if (dialog) { context_.open = false; tip_pinned_ = false; }
    if (dialog_.BottomKeypad()) dialog_.Touch(engine, pad.touching, pad.x, pad.y, now);
    pointer_.SetOverlay(context_.open || dialog);
    menu::desktop::PointerInput in;
    in.now = now;
    in.touching = touch_armed_ && pad.touching && !dialog_.BottomKeypad();
    in.touch_x = pad.x;
    in.touch_y = pad.y;
    in.slide_x = pad.slide_x;
    in.slide_y = pad.slide_y;
    // 左・右クリックのボタン（設定で選ぶ）。開いた時から押されていたら離すまで使わない（入力の枠を閉じた直後など）。
    const u16 clicks = static_cast<u16>(pad.buttons & ~ignored_held_);
    in.r = (clicks & left_buttons_) != 0;
    in.l = (clicks & right_buttons_) != 0;
    menu::desktop::PointerEvent events[menu::desktop::Pointer::kMaxEvents];
    const unsigned n = pointer_.Step(in, desktop_, events);
    for (unsigned i = 0; i < n; ++i) {
        if (!dialog) Click(events[i], engine, now);
        else if (events[i].kind == desk::EventKind::Click) dialog_.Click(engine, events[i].x, events[i].y, now);
    }
    // マウスの音: 指を置く・ボタンを押す・離す（タップは押して少し後に離す）・擦る（指の速さで変わる）。
    const auto edges = pointer_.LastEdges();
    if (edges.touch && !edges.down) ui::sfx::Play(ui::sfx::Sound::Place, 0.45f);
    if (edges.tap) {
        ui::sfx::Play(ui::sfx::Sound::ClickDown);
        tap_up_at_ = now + kTapUpDelayMs;
    } else {
        if (edges.down) ui::sfx::Play(ui::sfx::Sound::ClickDown);
        if (edges.up) ui::sfx::Play(ui::sfx::Sound::ClickUp);
    }
    if (tap_up_at_ && static_cast<std::int32_t>(now - tap_up_at_) >= 0) {
        ui::sfx::Play(ui::sfx::Sound::ClickUp);
        tap_up_at_ = 0;
    }
    ui::sfx::Slide(pointer_.Speed(), now);
    if (dialog) {
        // スライダーは押した所でつかみ、押している間カーソルに合わせ、離すと放す。ボタンは A 決定・B 取消・十字。
        if (edges.down) dialog_.Press(pointer_.X(), pointer_.Y());
        dialog_.Drag(pointer_.X());
        if (edges.up) dialog_.Release();
        dialog_.Keys(engine, static_cast<u16>(pressed & ~ignored_held_), now);
        ignored_held_ &= static_cast<u16>(pad.buttons);
        dialog_.Sync(engine);
        pointer_.SetOverlay(context_.open || dialog_.Active());
        return false;
    }
    // 右クリックのメニューの近道（開いた後の新しい押下だけ）: X は適用、Y はホットキー。
    if (context_.open && !context_fresh_ && (pressed & (ui::input::button::X | ui::input::button::Y))) {
        const char *hint = (pressed & ui::input::button::X) ? "X" : "Y";
        for (unsigned i = 0; i < context_.count; ++i)
            if (*context_.entries[i].hint == *hint && context_.entries[i].enabled) {
                RunContext(context_.entries[i], engine, now);
                context_.open = false;
                break;
            }
    }
    context_fresh_ = false;
    // 十字キー（カーソルの下の窓、無ければ前面の窓）: 上下は押している間スクロール、左で戻る、右で進む。
    const auto hover = pointer_.Hover(desktop_);
    const u16 target = hover.id ? hover.id : desktop_.FrontId();
    bool changed = false;
    // 戻る・進むはマウスのボタンと同じ音（押す・少し後に離す）。
    if (pressed & (ui::input::button::Left | ui::input::button::Right)) {
        ui::sfx::Play(ui::sfx::Sound::ClickDown);
        tap_up_at_ = now + kTapUpDelayMs;
    }
    if (pressed & ui::input::button::Left) changed |= desktop_.Back(target);
    if (pressed & ui::input::button::Right) changed |= desktop_.Forward(target);
    // 開いた時から押されていたボタンは、離すまで使わない。
    const u16 usable = static_cast<u16>(pad.buttons & ~ignored_held_);
    ignored_held_ &= static_cast<u16>(pad.buttons);
    const int dir = (usable & ui::input::button::Down) ? 1 : (usable & ui::input::button::Up) ? -1 : 0;
    const desk::Window *w = desktop_.Find(target);
    const u16 before = w ? w->place.scroll : 0;
    if (!context_.open) StepScroll(now, dir, target, engine); // メニューの間はスクロールしない
    if (w && desktop_.Find(target) && desktop_.Find(target)->place.scroll != before) changed = true;
    if (changed) context_.open = false; // 中身が変わったらメニューの対象も無くなる
    // 対象の窓が閉じた・場所が変わったメニューは閉じる。
    if (context_.open) {
        const desk::Window *cw = desktop_.Find(context_.window);
        bool present = false;
        if (cw) {
            u16 items[kChildren];
            const auto n = desk::FolderChildren(engine, cw->place.folder, kRootFolder, items, kChildren);
            for (std::size_t i = 0; i < n; ++i) present = present || items[i] == context_.item;
        }
        if (!present) context_.open = false;
    }
    pointer_.SetOverlay(context_.open); // このフレームで開いた・閉じたメニューを、描く時の表示に反映する
    StepTooltip(now, engine);
    return false;
}

core::input_block::Claim DesktopSession::Demand() const {
    if (!active_) return {};
    // 開いている間はボタンとタッチをゲームに渡さない（下画面はゲームの画面のまま、触っても効かない）。
    return {block::group::Buttons | block::part::Touch | block::part::SlidePad, 0};
}

void DesktopSession::DrawTop(renderer::Canvas &canvas, const menu::Engine &engine) const {
    if (!active_) return;
    CanvasSurface surface(canvas, renderer::Screen::Top);
    desk::PaintInput in;
    in.desktop = &desktop_;
    in.engine = &engine;
    in.root = kRootFolder;
    in.cursor_x = pointer_.X();
    in.cursor_y = pointer_.Y();
    in.hover = pointer_.Hover(desktop_);
    in.modal = modal_;
    if (context_.open && !context_placed_) {
        desk::PlaceContext(context_, surface, context_x_, context_y_);
        context_placed_ = true;
    }
    in.context = &context_;
    in.tooltip = dialog_.Active() ? nullptr : Tooltip(now_, engine);
    in.dialog = &dialog_;
    desk::Paint(surface, in, taskbar_);
}

void DesktopSession::DrawBottom(renderer::Canvas &canvas) const {
    if (!BottomVisible()) return;
    CanvasSurface surface(canvas, renderer::Screen::Bottom);
    dialog_.PaintBottom(surface);
}
} // namespace gohan::features::menu_screen
