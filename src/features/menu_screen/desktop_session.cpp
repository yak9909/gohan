#include "features/menu_screen/desktop_session.hpp"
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
constexpr std::uint32_t kField = 0xC80D141Cu, kWhite = 0xFFFBFDFDu, kBlack = 0xFF000000u;

const menu::Engine *folder_engine = nullptr; // Restore の検査だけが使う
bool FolderOk(u16 place) {
    if (place == kRootFolder) return true;
    if (!folder_engine || place >= folder_engine->Count()) return false;
    return folder_engine->Def(place).control == menu::Control::Folder && !folder_engine->Hidden(place);
}

// 中身（項目の行）の範囲。住所の行の下から窓の下の縁まで。
desk::Rect ContentRect(const desk::Rect &r) {
    return {r.x + 1, r.y + kRowTop - 1, r.width - 2, r.height - kRowTop};
}
// y にある項目の番号（先頭からの通し）。行の間・範囲の外は -1。px はスクロールの表示の位置。
int ItemAt(const desk::Rect &r, int y, int px) {
    const desk::Rect c = ContentRect(r);
    if (y < c.y || y >= c.y + c.height) return -1;
    const int dy = y - (r.y + kRowTop) + px;
    return dy < 0 || dy % kRowPitch >= kRowHeight ? -1 : dy / kRowPitch;
}
// 全体が見える行の数（スクロールの上限を決める）。
unsigned VisibleRows(const desk::Rect &r) {
    const int room = r.height - kRowTop - 4;
    return room < kRowHeight ? 0u : std::min<unsigned>(kMaxRows, static_cast<unsigned>((room - kRowHeight) / kRowPitch + 1));
}
const char *FolderTitle(const menu::Engine &engine, u16 place) {
    return place == kRootFolder ? "GOHAN" : engine.Def(place).label;
}
} // namespace

void DesktopSession::Open(const menu::Engine &engine, u16 held) {
    folder_engine = &engine;
    desktop_ = desk::Desktop{};
    if (!has_kept_ || !desktop_.Restore(kept_, FolderOk, kRootFolder) || !desktop_.Count())
        desktop_.Open(kRootFolder, desk::kRootRect);
    pointer_.Reset(200, 120);
    touch_armed_ = false;
    prev_held_ = held; // 開いた時に押されていたボタン（一覧を閉じた SELECT など）は、離すまで使わない
    for (auto &s : smooth_) s = Smooth{};
    for (unsigned i = 0; i < desktop_.Count(); ++i)
        smooth_[i] = {desktop_.At(i).id, static_cast<float>(desktop_.At(i).place.scroll * kRowPitch)};
    active_ = true;
}

float DesktopSession::ScrollPx(u16 id) const {
    for (const auto &s : smooth_)
        if (s.id == id) return s.px;
    const desk::Window *w = desktop_.Find(id);
    return w ? static_cast<float>(w->place.scroll * kRowPitch) : 0.0f;
}

// 表示の位置を、行の位置へ毎フレーム 4 割ずつ近づける（半画素より近ければ揃える）。
void DesktopSession::StepScroll() {
    Smooth next[desk::kWindowCapacity]{};
    for (unsigned i = 0; i < desktop_.Count(); ++i) {
        const desk::Window &w = desktop_.At(i);
        const float target = static_cast<float>(w.place.scroll * kRowPitch);
        float px = target;
        for (const auto &s : smooth_)
            if (s.id == w.id) px = s.px;
        const float diff = target - px;
        px = diff > -0.5f && diff < 0.5f ? target : px + diff * 0.4f;
        next[i] = {w.id, px};
    }
    for (unsigned i = 0; i < desk::kWindowCapacity; ++i) smooth_[i] = next[i];
}

void DesktopSession::Close() {
    kept_ = desktop_.Save(); // 起動中だけ保持する
    has_kept_ = true;
    active_ = false;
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
    const int at = ItemAt(w->rect, event.y, static_cast<int>(ScrollPx(w->id) + 0.5f));
    if (at < 0) return;
    u16 items[64];
    const auto n = engine.Children(EngineFolder(w->place.folder), items, 64);
    const unsigned index = static_cast<unsigned>(at);
    if (index >= n) return;
    if (engine.Def(items[index]).control == menu::Control::Folder)
        desktop_.Navigate(w->id, items[index]);
    // 項目の切り替え・入力は段 5（右クリックのメニューと入力の枠）で結ぶ。
}

bool DesktopSession::Step(std::uint32_t now, const ui::input::Snapshot &pad, bool select, bool menu_busy,
                          const menu::Engine &engine) {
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
    for (unsigned i = 0; i < n; ++i) Click(events[i], engine);
    // 十字キー（カーソルの下の窓、無ければ前面の窓）: 上下でスクロール、左で戻る、右で進む。
    const auto hover = pointer_.Hover(desktop_);
    const u16 target = hover.id ? hover.id : desktop_.FrontId();
    if (pressed & ui::input::button::Left) desktop_.Back(target);
    if (pressed & ui::input::button::Right) desktop_.Forward(target);
    const int dir = (pressed & ui::input::button::Down) ? 1 : (pressed & ui::input::button::Up) ? -1 : 0;
    if (const desk::Window *w = dir ? desktop_.Find(target) : nullptr) {
        u16 items[64];
        const auto count = static_cast<int>(engine.Children(EngineFolder(w->place.folder), items, 64));
        const int rows = static_cast<int>(VisibleRows(w->rect));
        const int top = std::clamp(static_cast<int>(w->place.scroll) + dir, 0, std::max(0, count - rows));
        desktop_.SetScroll(w->id, static_cast<u16>(top));
    }
    StepScroll();
    return false;
}

core::input_block::Claim DesktopSession::Demand() const {
    if (!active_) return {};
    // 開いている間はボタンとタッチをゲームに渡さない（下画面はゲームの画面のまま、触っても効かない）。
    return {block::group::Buttons | block::part::Touch, 0};
}

void DesktopSession::DrawTop(renderer::Canvas &canvas, const menu::Engine &engine) const {
    if (!active_) return;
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
        canvas.EndClip();
        // 項目: スクロールの表示の位置だけずらして描き、中身の範囲で切り取る。
        // 行の帯は途中まで見える。文字は全体が範囲に入る時だけ出る（ゲームの文字は途中で切れない）。
        const desk::Rect content = ContentRect(r);
        canvas.BeginClip({content.x, content.y, content.width, content.height});
        u16 items[64];
        const auto n = engine.Children(EngineFolder(w.place.folder), items, 64);
        const int px = static_cast<int>(ScrollPx(w.id) + 0.5f);
        const int hover_item = hover.id == w.id && hover.part == desk::Part::Content ? ItemAt(r, pointer_.Y(), px) : -1;
        for (unsigned j = static_cast<unsigned>(px / kRowPitch); j < n; ++j) {
            const u16 item = items[j];
            const int y = r.y + kRowTop + static_cast<int>(j) * kRowPitch - px;
            if (y >= content.y + content.height) break;
            if (static_cast<int>(j) == hover_item) canvas.FillRect({r.x + 3, y, r.width - 6, kRowHeight}, kHover);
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
    // カーソル（段 6 でゲームの手に替える）。端の上では青。
    const int cx = pointer_.X(), cy = pointer_.Y();
    const std::uint32_t ink = hover.part == desk::Part::Edge ? kAccent : kWhite;
    canvas.FillRect({cx - 1, cy - 1, 7, 7}, kBlack);
    canvas.FillRect({cx, cy, 5, 5}, ink);
}
} // namespace gohan::features::menu_screen
