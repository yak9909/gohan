#include "features/menu_screen/desktop_session.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include <algorithm>
#include <cstdio>

namespace gohan::features::menu_screen {
namespace {
namespace desk = menu::desktop;
namespace renderer = ui::renderer;
namespace block = core::input_block;
using menu::u16;

// root の窓の場所（エンジンの根は kNoItem なので、窓の状態では別の値で表す）。
constexpr u16 kRootFolder = 0xFFFE;
u16 EngineFolder(u16 place) { return place == kRootFolder ? menu::kNoItem : place; }

// 窓の中の配置（段 4 で見本の値に仕上げる）。
constexpr int kTitle = desk::kTitleHeight, kAddress = 15, kRowTop = 2 + kTitle + kAddress + 2, kRowPitch = 16;
constexpr int kRowHeight = 15;
constexpr unsigned kMaxRows = 9;

// 色（0xAARRGGBB）。見本 B の値。不透明度の低い色は成分で書く。
constexpr std::uint32_t Argb(unsigned a, unsigned r, unsigned g, unsigned b) { return a << 24 | r << 16 | g << 8 | b; }
constexpr std::uint32_t kPanel = 0xC7181A1Du, kEdge = 0xFF20272Fu, kTitleBand = Argb(72, 0, 0, 0);
constexpr std::uint32_t kText = 0xFFD5DADFu, kSub = 0xFFA4A9AEu, kAccent = 0xFF189FFEu, kHover = Argb(30, 255, 255, 255);
constexpr std::uint32_t kPadEdge = Argb(60, 0xD5, 0xDA, 0xDF);
constexpr std::uint32_t kField = 0xC80D141Cu, kWhite = 0xFFFBFDFDu, kBlack = 0xFF000000u;

const menu::Engine *folder_engine = nullptr; // Restore の検査だけが使う
bool FolderOk(u16 place) {
    if (place == kRootFolder) return true;
    if (!folder_engine || place >= folder_engine->Count()) return false;
    return folder_engine->Def(place).control == menu::Control::Folder && !folder_engine->Hidden(place);
}

int RowAt(const desk::Rect &r, int y) {
    const int dy = y - (r.y + kRowTop);
    return dy < 0 || dy % kRowPitch >= kRowHeight ? -1 : dy / kRowPitch;
}
unsigned VisibleRows(const desk::Rect &r) {
    const int room = r.height - kRowTop - 4;
    return room < kRowHeight ? 0u : std::min<unsigned>(kMaxRows, static_cast<unsigned>((room - kRowHeight) / kRowPitch + 1));
}
const char *FolderTitle(const menu::Engine &engine, u16 place) {
    return place == kRootFolder ? "GOHAN" : engine.Def(place).label;
}
} // namespace

void DesktopSession::Open(const menu::Engine &engine) {
    folder_engine = &engine;
    desktop_ = desk::Desktop{};
    if (!has_kept_ || !desktop_.Restore(kept_, FolderOk, kRootFolder) || !desktop_.Count())
        desktop_.Open(kRootFolder, desk::kRootRect);
    pointer_.Reset(200, 120);
    touch_armed_ = false;
    prev_held_ = 0;
    ui::bottom_screen_lease::Acquire(kLeaseOwner);
    stage_ = Stage::Leasing;
}

void DesktopSession::Close() {
    kept_ = desktop_.Save(); // 起動中だけ保持する
    has_kept_ = true;
    ui::bottom_screen_lease::Release(kLeaseOwner);
    stage_ = Stage::Closing;
}

void DesktopSession::BottomCleared() {
    if (stage_ != Stage::Closing) return;
    if (ui::bottom_screen_lease::ResourcesReturned(kLeaseOwner)) stage_ = Stage::Idle;
}

void DesktopSession::Click(const desk::PointerEvent &event, const menu::Engine &engine) {
    const desk::Window *w = desktop_.Find(event.hit.id);
    if (!w) return;
    if (event.kind == desk::EventKind::Close) {
        desktop_.Close(w->id);
        return;
    }
    if (event.kind != desk::EventKind::Click || event.hit.part != desk::Part::Content) return;
    // 住所の行の ◀ で戻る
    if (event.y < w->rect.y + kRowTop && event.y >= w->rect.y + 2 + kTitle && event.x < w->rect.x + 14) {
        desktop_.Back(w->id);
        return;
    }
    const int row = RowAt(w->rect, event.y);
    if (row < 0 || row >= static_cast<int>(VisibleRows(w->rect))) return;
    u16 items[64];
    const auto n = engine.Children(EngineFolder(w->place.folder), items, 64);
    const unsigned index = w->place.scroll + static_cast<unsigned>(row);
    if (index >= n) return;
    if (engine.Def(items[index]).control == menu::Control::Folder)
        desktop_.Navigate(w->id, items[index]);
    // 項目の切り替え・入力は段 5（右クリックのメニューと入力の枠）で結ぶ。
}

bool DesktopSession::Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy,
                          const menu::Engine &engine) {
    folder_engine = &engine;
    switch (stage_) {
    case Stage::Idle:
        if (open_requested_ && !menu_busy) {
            open_requested_ = false;
            Open(engine);
        }
        return false;
    case Stage::Closing:
        return select; // 閉じている途中の SELECT は捨てる
    case Stage::Leasing:
        if (select) { Close(); return true; }
        if (ui::bottom_screen_lease::Status().hidden) stage_ = Stage::Active;
        return false;
    case Stage::Active:
        break;
    }
    if (select) { Close(); return true; }
    if (!ui::bottom_screen_lease::Status().hidden) { // ゲームが下画面を戻した（部屋の移動など）
        Close();
        return false;
    }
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
    for (unsigned i = 0; i < n; ++i) Click(events[i], engine);
    // 十字キーでスクロール（カーソルの下の窓、無ければ前面の窓）。
    const u16 pressed = static_cast<u16>(pad.buttons & ~prev_held_);
    prev_held_ = static_cast<u16>(pad.buttons);
    const int dir = (pressed & ui::input::button::Down) ? 1 : (pressed & ui::input::button::Up) ? -1 : 0;
    if (dir) {
        const auto hover = pointer_.Hover(desktop_);
        const desk::Window *w = desktop_.Find(hover.id ? hover.id : desktop_.FrontId());
        if (w) {
            u16 items[64];
            const auto count = static_cast<int>(engine.Children(EngineFolder(w->place.folder), items, 64));
            const int rows = static_cast<int>(VisibleRows(w->rect));
            const int top = std::clamp(static_cast<int>(w->place.scroll) + dir, 0, std::max(0, count - rows));
            desktop_.SetScroll(w->id, static_cast<u16>(top));
        }
    }
    return false;
}

core::input_block::Claim DesktopSession::Demand() const {
    if (stage_ == Stage::Idle) return {};
    // 開いている間はボタンをゲームに渡さない。タッチは下画面を借りてから止める（ゲームが閉じる操作を進められるよう）。
    block::Mask mask = block::group::Buttons;
    if (stage_ == Stage::Active) mask |= block::part::Touch;
    return {mask, 0};
}

void DesktopSession::DrawTop(renderer::Canvas &canvas, const menu::Engine &engine) const {
    if (stage_ != Stage::Active && stage_ != Stage::Leasing) return;
    const auto hover = pointer_.Hover(desktop_);
    for (unsigned order = 0; order < desktop_.Count(); ++order) {
        const desk::Window &w = desktop_.At(order);
        const desk::Rect &r = w.rect;
        const bool front = w.id == desktop_.FrontId();
        canvas.FillRect({r.x, r.y, r.width, r.height}, kPanel);
        canvas.FrameRect({r.x, r.y, r.width, r.height}, kEdge);
        canvas.FillRect({r.x + 1, r.y + 1, r.width - 2, kTitle}, kTitleBand);
        canvas.FillRect({r.x + 1, r.y + 1 + kTitle, r.width - 2, 1}, kEdge);
        canvas.BeginClip({r.x + 1, r.y + 1, r.width - 2, r.height - 2});
        canvas.Text(r.x + 7, r.y + 4, FolderTitle(engine, w.place.folder), front ? kText : kSub);
        canvas.Text(r.x + r.width - 13, r.y + 4, "x", front ? kSub : kEdge);
        // 住所の行
        canvas.Text(r.x + 5, r.y + 2 + kTitle + 2, "<", w.depth ? kText : kEdge);
        canvas.FillRect({r.x + 14, r.y + 2 + kTitle + 1, r.width - 18, kAddress - 2}, kField);
        char path[64];
        std::snprintf(path, sizeof(path), "GOHAN%s%s", w.place.folder == kRootFolder ? "" : " > ",
                      w.place.folder == kRootFolder ? "" : engine.Def(w.place.folder).label);
        canvas.Text(r.x + 19, r.y + 2 + kTitle + 2, path, kSub);
        // 項目（カーソルの下の行だけ白の極薄）
        u16 items[64];
        const auto n = engine.Children(EngineFolder(w.place.folder), items, 64);
        const unsigned rows = VisibleRows(r);
        const int hover_row = hover.id == w.id && hover.part == desk::Part::Content ? RowAt(r, pointer_.Y()) : -1;
        for (unsigned i = 0; i < rows && w.place.scroll + i < n; ++i) {
            const u16 item = items[w.place.scroll + i];
            const int y = r.y + kRowTop + static_cast<int>(i) * kRowPitch;
            if (static_cast<int>(i) == hover_row) canvas.FillRect({r.x + 3, y, r.width - 6, kRowHeight}, kHover);
            const auto view = engine.View(item);
            const bool folder = engine.Def(item).control == menu::Control::Folder;
            canvas.Text(r.x + 9, y + 3, engine.Def(item).label, view.disabled ? kSub : kText);
            const char *value = folder ? ">" : view.value;
            if (value && *value)
                canvas.Text(r.x + r.width - 8 - renderer::MeasureText(value), y + 3, value, folder ? kAccent : kSub);
        }
        canvas.EndClip();
        // カーソルが乗った端を青く
        if (hover.id == w.id && hover.part == desk::Part::Edge) {
            if (hover.edges & desk::EdgeLeft) canvas.FillRect({r.x, r.y, 1, r.height}, kAccent);
            if (hover.edges & desk::EdgeRight) canvas.FillRect({r.x + r.width - 1, r.y, 1, r.height}, kAccent);
            if (hover.edges & desk::EdgeTop) canvas.FillRect({r.x, r.y, r.width, 1}, kAccent);
            if (hover.edges & desk::EdgeBottom) canvas.FillRect({r.x, r.y + r.height - 1, r.width, 1}, kAccent);
        }
    }
    if (stage_ == Stage::Leasing) {
        canvas.Text(8, 222, "下画面の準備中…", kSub);
        return;
    }
    // カーソル（段 6 でゲームの手に替える）。端の上では青。
    const int cx = pointer_.X(), cy = pointer_.Y();
    const std::uint32_t ink = hover.part == desk::Part::Edge ? kAccent : kWhite;
    canvas.FillRect({cx - 1, cy - 1, 7, 7}, kBlack);
    canvas.FillRect({cx, cy, 5, 5}, ink);
}

void DesktopSession::DrawBottom(renderer::Canvas &canvas) const {
    if (stage_ != Stage::Active) return;
    canvas.FillRect({2, 2, 316, 236}, kPanel);
    canvas.FrameRect({2, 2, 316, 236}, kEdge);
    canvas.FrameRect({10, 10, 300, 196}, kPadEdge);
    const char *hint = "ドラッグでカーソルを動かす";
    canvas.Text(160 - renderer::MeasureText(hint) / 2, 100, hint, kSub);
    const char *tap = "タップで決定（R と同じ）";
    canvas.Text(160 - renderer::MeasureText(tap) / 2, 116, tap, 0xFF69727Au);
    canvas.Text(14, 216, "R 決定　L メニュー　十字 スクロール", kSub);
    canvas.Text(306 - renderer::MeasureText("SELECT 閉じる"), 216, "SELECT 閉じる", kSub);
}
} // namespace gohan::features::menu_screen
