#include "features/menu_screen/desktop_session.hpp"
#include "features/menu_screen/canvas_surface.hpp"
#include "menu/desktop_paint.hpp"
#include <algorithm>

namespace gohan::features::menu_screen {
namespace {
namespace desk = menu::desktop;
namespace renderer = ui::renderer;
namespace block = core::input_block;
using menu::u16;

// root の窓の場所（エンジンの根は kNoItem なので、窓の状態では別の値で表す）。
constexpr u16 kRootFolder = 0xFFFE;
u16 EngineFolder(u16 place) { return place == kRootFolder ? menu::kNoItem : place; }
constexpr std::size_t kChildren = 64;

// 十字のスクロールの速さ（画素/ミリ秒）。押し始めは遅く、kScrollRampMs かけて速くする。
constexpr float kScrollSlow = 0.08f, kScrollFast = 0.32f;
constexpr std::uint32_t kScrollRampMs = 600, kScrollMaxStepMs = 100;

const menu::Engine *folder_engine = nullptr; // Restore の検査だけが使う
bool FolderOk(u16 place) {
    if (place == kRootFolder) return true;
    if (!folder_engine || place >= folder_engine->Count()) return false;
    return folder_engine->Def(place).control == menu::Control::Folder && !folder_engine->Hidden(place);
}
} // namespace

void DesktopSession::Open(const menu::Engine &engine, u16 held) {
    folder_engine = &engine;
    desktop_ = desk::Desktop{};
    if (!has_kept_ || !desktop_.Restore(kept_, FolderOk, kRootFolder) || !desktop_.Count())
        desktop_.Open(kRootFolder, desk::kRootRect);
    pointer_.Reset(200, 120);
    pointer_.SetEmptyTest([](void *context, const desk::Hit &hit, int x, int y) {
        auto &self = *static_cast<DesktopSession *>(context);
        const desk::Window *w = self.desktop_.Find(hit.id);
        if (!w || !folder_engine || desk::BackAt(*w, x, y)) return false;
        const int at = desk::ItemAt(*w, w->place.folder == kRootFolder, x, y);
        u16 items[kChildren];
        const auto n = folder_engine->Children(EngineFolder(w->place.folder), items, kChildren);
        return at < 0 || static_cast<std::size_t>(at) >= n; // 項目の上でなければ空き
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
    }
    const desk::Window *w = dir ? desktop_.Find(target) : nullptr;
    if (!w) return;
    const float ramp = std::min(1.0f, static_cast<float>(now - scroll_start_) / kScrollRampMs);
    scroll_frac_ += (kScrollSlow + (kScrollFast - kScrollSlow) * ramp) * static_cast<float>(dt);
    const int step = static_cast<int>(scroll_frac_);
    scroll_frac_ -= static_cast<float>(step);
    u16 items[kChildren];
    const auto count = static_cast<int>(engine.Children(EngineFolder(w->place.folder), items, kChildren));
    const int limit = desk::MaxScroll(*w, w->place.folder == kRootFolder, count);
    const int top = std::clamp(static_cast<int>(w->place.scroll) + dir * step, 0, limit);
    desktop_.SetScroll(w->id, static_cast<u16>(top));
}

void DesktopSession::Close() {
    kept_ = desktop_.Save(); // 起動中だけ保持する
    has_kept_ = true;
    active_ = false;
}

void DesktopSession::Click(const desk::PointerEvent &event, menu::Engine &engine, std::uint32_t now) {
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
    const auto n = engine.Children(EngineFolder(w->place.folder), items, kChildren);
    if (static_cast<std::size_t>(at) >= n) return;
    const u16 item = items[at];
    const menu::Control control = engine.Def(item).control;
    if (control == menu::Control::Folder) desktop_.Navigate(w->id, item);
    // 通常の決定: 切り替えと実行は既存の規則で（数・選択の入力の枠は段 5 で窓の上に出す）。
    else if (control == menu::Control::Toggle || control == menu::Control::Action) engine.Activate(item, now);
}

bool DesktopSession::Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy,
                          menu::Engine &engine) {
    folder_engine = &engine;
    if (!active_) {
        if (open_requested_ && !menu_busy) {
            open_requested_ = false;
            Open(engine, static_cast<u16>(pad.buttons));
        }
        return false;
    }
    const u16 pressed = static_cast<u16>(pad.buttons & ~prev_held_);
    prev_held_ = static_cast<u16>(pad.buttons);
    if (select || (pressed & ui::input::button::Select)) { Close(); return true; }
    if (!pad.touching) touch_armed_ = true;
    menu::desktop::PointerInput in;
    in.now = now;
    in.touching = touch_armed_ && pad.touching;
    in.touch_x = pad.x;
    in.touch_y = pad.y;
    in.r = (pad.buttons & ui::input::button::R) != 0;
    in.l = (pad.buttons & ui::input::button::L) != 0;
    menu::desktop::PointerEvent events[menu::desktop::Pointer::kMaxEvents];
    const unsigned n = pointer_.Step(in, desktop_, events);
    for (unsigned i = 0; i < n; ++i) Click(events[i], engine, now);
    // 十字キー（カーソルの下の窓、無ければ前面の窓）: 上下は押している間スクロール、左で戻る、右で進む。
    const auto hover = pointer_.Hover(desktop_);
    const u16 target = hover.id ? hover.id : desktop_.FrontId();
    bool changed = false;
    if (pressed & ui::input::button::Left) changed |= desktop_.Back(target);
    if (pressed & ui::input::button::Right) changed |= desktop_.Forward(target);
    // 開いた時から押されていたボタンは、離すまで使わない。
    const u16 usable = static_cast<u16>(pad.buttons & ~ignored_held_);
    ignored_held_ &= static_cast<u16>(pad.buttons);
    const int dir = (usable & ui::input::button::Down) ? 1 : (usable & ui::input::button::Up) ? -1 : 0;
    const desk::Window *w = desktop_.Find(target);
    const u16 before = w ? w->place.scroll : 0;
    StepScroll(now, dir, target, engine);
    if (w && desktop_.Find(target) && desktop_.Find(target)->place.scroll != before) changed = true;
    // 押している間（R・ダブルタップ長押し）に中身が変わったら、離しても前の所の項目を決定しない。
    if (changed) pointer_.CancelPress();
    return false;
}

core::input_block::Claim DesktopSession::Demand() const {
    if (!active_) return {};
    // 開いている間はボタンとタッチをゲームに渡さない（下画面はゲームの画面のまま、触っても効かない）。
    return {block::group::Buttons | block::part::Touch, 0};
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
    desk::Paint(surface, in, taskbar_);
}
} // namespace gohan::features::menu_screen
