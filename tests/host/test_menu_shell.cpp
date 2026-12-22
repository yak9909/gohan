// CA2 の画面・ボタン操作・タッチの無視と通知を、実際の Shell で確かめる。
#include "menu/paint.hpp"
#include "menu/sample_items.hpp"
#include "menu_ids.hpp"
#include "menu_rig.hpp"
#include <cstdio>
#include <cstring>
#include <algorithm>
using namespace menu_test;
namespace {
u16 Idx(MenuId id) { return static_cast<u16>(id); }
void Budget(const RecordingSurface &s) { assert(s.dropped == 0 && s.texts <= int(gohan::core::limits::RendererTexts) && s.rects <= int(gohan::core::limits::RendererRects)); }
class LayoutSurface : public RecordingSurface {
  public:
    mutable unsigned measures = 0;
    int Measure(std::string_view t, bool n = false, unsigned scale = 1) const override {
        if (!painting_) ++measures;
        return RecordingSurface::Measure(t, n, scale);
    }
    void Text(int x, int y, std::string_view t, u32 c, bool n = false, unsigned scale = 1) override {
        painting_ = true;
        RecordingSurface::Text(x, y, t, c, n, scale);
        painting_ = false;
    }
  private:
    bool painting_ = false;
};
void NoticeLayoutReuse() {
    NoticeQueue queue;
    const Notice notice{"長い題を表示中に省略して使い回す通知の見本です", "A long body wraps onto three lines and is not measured again while the limit stays.", false};
    queue.Add(notice, 1000);
    LayoutSurface cold;
    queue.Draw(cold, 1000, false);
    assert(cold.measures > 0);
    LayoutSurface held;
    queue.Draw(held, 1700, false);
    assert(held.measures == 0 && held.texts > 1);
    // 通知数が増えて行数上限が変わった時は本文を組み直す。
    for (unsigned i = 0; i < 6; ++i) queue.Add(notice, 1700);
    LayoutSurface crowded;
    queue.Draw(crowded, 2400, false);
    assert(crowded.measures > 0);
    LayoutSurface same;
    queue.Draw(same, 2433, false);
    assert(same.measures == 0);
    // 退場へ移した通知の写し、空いた枠の再利用も古い題を残さない。
    queue.Add({"別の題", "別の本文", true}, 2433);
    LayoutSurface leaving;
    queue.Draw(leaving, 2433, false);
    LayoutSurface next;
    queue.Draw(next, 2833, false);
    assert(next.HasText("別の題"));
    queue.Add({"再利用", "新しい本文", false}, 10000);
    LayoutSurface reused;
    queue.Draw(reused, 10700, false);
    assert(reused.HasText("再利用") && reused.HasText("新しい本文"));
}
void Enter(Rig &r) { r.Open(); r.Tap(key::A); r.Advance(400); }
bool Part(const RecordingSurface &s, const char *name, int x = -999, int y = -999) {
    for (const auto &c : s.commands) if (c.kind != Command::Text && c.text == name && (x == -999 || c.bounds.x == x) && (y == -999 || c.bounds.y == y)) return true;
    return false;
}
void Scene() {
    NoticeLayoutReuse();
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount); assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount));
    assert(r.Draw().commands.empty()); r.Open();
    auto s = r.Draw(); Budget(s);
    assert(Part(s, "window", 4, 4) && Part(s, "window", 236, 4));
    assert(s.HasText("GOHAN") && s.HasText("見本") && s.HasText("1/5"));
    assert(s.HasText("プレイヤー") && s.HasText("アイテム") && s.HasText("村") && s.HasText("ゲーム"));
    assert(Part(s, "finger", 12, 31) || Part(s, "finger", 13, 31));
    r.TapAt(40, 40); assert(r.engine.Depth() == 0);
    r.Tap(key::A); r.Advance(400); s = r.Draw(); Budget(s);
    assert(r.engine.Depth() == 1 && r.shell.panel().Rows() == 10);
    assert(Part(s, "switch.track") && Part(s, "hotkey.selected", 23, 27));
    assert(s.HasText("見本のフラグ") && s.HasText("OFF") && s.HasText("ホットキー"));
    const u16 flag = Idx(MenuId::SampleFlag);
    r.TapAt(40, 70); assert(r.engine.Selected() == flag);
    r.Tap(key::A); s = r.Draw(); assert(Part(s, "switch.track") && s.HasText("1変更"));
    r.Tap(key::X); s = r.Draw(); assert(s.HasText("待機") && Part(s, "switch.track"));
    r.Tap(key::Down); r.Tap(key::Down); r.Advance(200); r.Tap(key::A);
    s = r.Draw(); Budget(s); assert(Part(s, "button.reserved") && s.HasText("予約"));
    assert(s.FindText("予約:")->color == ca::Color::Sub);
    r.Tap(key::X); s = r.Draw(); assert(s.HasText("OK") && sample::Get().stamps == 1);
    r.Advance(900); assert(!r.Draw().HasText("OK"));
    r.Tap(key::B); r.Tap(key::Select); r.Advance(400);
    assert(!r.engine.Visible());
}
void DialogAndHold() {
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount); assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount)); Enter(r);
    assert(r.engine.SetValue(Idx(MenuId::SampleFlag), 1));
    r.Hold(key::X); r.Advance(100); auto s = r.Draw(); Budget(s);
    assert(s.HasText("全適用") && s.HasText("離すと取消"));
    bool early = false;
    for (const auto &c : s.commands) early |= c.kind == Command::Fill && c.color == ca::Color::Hold::Early;
    assert(early);
    r.Advance(300); s = r.Draw(); bool late = false;
    for (const auto &c : s.commands) late |= c.kind == Command::Fill && c.color == ca::Color::Hold::Late;
    assert(late); r.Advance(300); r.Release(); r.Advance(200); s = r.Draw(); Budget(s);
    assert(r.engine.Dialog() == DialogKind::ApplyAll && Part(s, "notice.window", 106, 71)); // 確認の窓の地は通知と同じ（K1）
    assert(Part(s, "button.normal"));
    assert(s.HasText("確認") && s.HasText("全ての変更を適用しますか？"));
    r.TapAt(140, 126); assert(r.engine.Dialog() != DialogKind::None);
    r.Tap(key::B); assert(r.engine.Dialog() == DialogKind::None && !r.engine.DialogYes());
    // 取り消しは「キャンセル」を選んだ状態で閉じる。選んだ状態を見せてから、確認を退場させる。
    const Rect cancel = DialogOption(Bounds(ca::Dialog::Rect), 1);
    s = r.Draw(); Budget(s);
    assert(s.HasText("全ての変更を適用しますか？") && s.HasText("キャンセル") && Part(s, "button.normal"));
    assert(Part(s, "finger", cancel.x + ca::Cursor::Offset[0], cancel.y + ca::Cursor::Offset[1] - 1));
    r.Advance(128); s = r.Draw();
    const Command *fading = s.FindText("全ての変更を");
    assert(fading && (fading->color >> 24) > 0 && (fading->color >> 24) < 0xFF);
    r.Advance(400); assert(!r.Draw().HasText("全ての変更を"));
    r.Tap(key::Select); r.Advance(200); assert(r.engine.Dialog() == DialogKind::Close);
    // 「キャンセル」を選んだ A も同じ取り消し。「はい」の A も選んだ答えを残して退場する。
    r.Tap(key::Right); r.Tap(key::A); s = r.Draw();
    assert(r.engine.Visible() && s.HasText("変更を適用しますか？") && s.HasText("キャンセル"));
    r.Advance(400); r.Tap(key::Select); r.Advance(200); assert(r.engine.Dialog() == DialogKind::Close);
    r.Tap(key::A); assert(r.Draw().HasText("キャンセル"));
    r.Advance(400); assert(!r.engine.Visible() && r.engine.Applied(Idx(MenuId::SampleFlag)));
}
void Notification() {
    NoticeQueue q; RecordingSurface s;
    Notice a{}; NoticeEffect(a, "見本のフラグ", true); q.Add(a, 1000);
    NoticeFailed(a, "見本の所持金", Result::NotReady); q.Add(a, 1100);
    NoticeExecuted(a, "見本のスタンプ"); q.Add(a, 1200);
    q.Draw(s, 1800, false); Budget(s);
    int windows = 0, bottom = 0;
    for (const auto &c : s.commands) if (c.kind == Command::Slice && c.text == "notice.window") {
        ++windows; assert(c.bounds.x == 246 && c.bounds.w == 150); bottom = std::max(bottom, c.bounds.y + c.bounds.h);
    }
    assert(windows == 3 && bottom == 236 && Part(s, "check") && Part(s, "bang"));
    assert(!q.Alive(6000));

    NoticeQueue entering;
    NoticeEffect(a, "見本のフラグ", true); entering.Add(a, 1000);
    NoticeExecuted(a, "見本のスタンプ"); entering.Add(a, 1100);
    NoticeFailed(a, "見本の所持金", Result::NotReady); entering.Add(a, 2000);
    RecordingSurface early, settled;
    entering.Draw(early, 2048, false); entering.Draw(settled, 2400, false);
    std::vector<Rect> before, after;
    for (const auto &c : early.commands) if (c.kind == Command::Slice && c.text == "notice.window") before.push_back(c.bounds);
    for (const auto &c : settled.commands) if (c.kind == Command::Slice && c.text == "notice.window") after.push_back(c.bounds);
    assert(before.size() == 3 && after.size() == 3 && before[0].x > after[0].x);
    for (unsigned n = 0; n < 3; ++n) {
        assert(before[n].y == after[n].y && before[n].h == after[n].h);
        if (n) assert(before[n].x == after[n].x);
        if (n + 1 < 3) assert(before[n + 1].y + before[n + 1].h + ca::Notice::Gap == before[n].y);
    }
}
void TrimRules() {
    RecordingSurface s; char b[96];
    // 言葉の置き換えは廃止した（ゲームの書体で描くため）。
    assert(DisplayText("選ぶ / GOHAN の操作 / 離す") == "選ぶ / GOHAN の操作 / 離す");
    assert(Trim(s, "GOHAN の操作", 128, b, sizeof(b)) == "GOHAN の操作");
    assert(Trim(s, "長い名前（余分", 48, b, sizeof(b)) == "長い名前…");
    char lines[2][kLineBytes]; bool truncated = false;
    assert(Wrap(s, "長い名前を折り返す本文です", 32, lines, 2, &truncated) == 2 && truncated);
    assert(std::string(lines[1]).ends_with("…"));
    // 句読点・閉じ括弧・長音・小書きはぶら下げ、連続する時は前の字も次行へ送る。
    for (const char *text : {"あいうえ、ホットキー。", "あいうえ。", "あいうえ」かきくけーさしすせっそ",
                             "あいうえ。」かきくけ", "あいうえゃかきくけョさしすせ）そ"}) {
        char wrapped[12][kLineBytes];
        const int n = Wrap(s, text, 32, wrapped, 12, &truncated);
        assert(!truncated);
        std::string original;
        for (int i = 0; i < n; ++i) {
            const std::string_view line(wrapped[i]);
            assert(!line.empty() && s.Measure(line) <= 40);
            assert(std::string_view(ca::Trim::LineStartForbidden).find(line.substr(0, 3)) == std::string_view::npos);
            original += line;
        }
        assert(original == text);
    }
    char hung[2][kLineBytes];
    // 改行の字で行を分け、字としては出さない。
    assert(Wrap(s, "あい\nうえ", 200, hung, 2, &truncated) == 2 && !truncated && !std::strcmp(hung[0], "あい") && !std::strcmp(hung[1], "うえ"));
    assert(Wrap(s, "あい\n", 200, hung, 2, &truncated) == 1 && !truncated);
    assert(Wrap(s, "あ\n\nう", 200, hung, 2, &truncated) == 2 && truncated);
    assert(Wrap(s, "あいうえ。", 32, hung, 2, &truncated) == 1 && !truncated);
    assert(std::string(hung[0]) == "あいうえ。");
}

void SpacingAndSelection() {
    Rig r(kMenuItems, kMenuItemCount); Enter(r);
    auto s = r.Draw();
    const char *keys[] = {"key.bar.a", "key.bar.b", "key.bar.x", "key.bar.l", "key.bar.y"};
    const char *words[] = {"決定", "戻る", "適用", "戻し", "キー"};
    constexpr int iconX[] = {12, 52, 92, 130, 172};
    for (unsigned n = 0; n < 5; ++n) {
        const Command *icon = nullptr;
        for (const auto &c : s.commands) if (c.text == keys[n]) icon = &c;
        const Command *word = nullptr;
        for (const auto &c : s.commands) if (c.kind == Command::Text && c.text == words[n]) word = &c;
        assert(icon && word);
        const int width = n == 3 ? 13 : 11;
        assert(word->bounds.x == icon->bounds.x + width + 2);
        assert(icon->bounds.x == iconX[n]);
    }
    for (bool bar : {false, true}) {
        RecordingSurface icons;
        assert(KeyIcons(icons, 0, 0, key::L | key::Up, bar) == 33);
        assert(icons.commands.size() == 3);
        assert(icons.commands[0].bounds.x == 0 && icons.commands[1].bounds.x == 15 && icons.commands[2].bounds.x == 22);
    }
    r.Hold(key::Down); s = r.Draw();
    const auto *moving = s.FindText("見本の押下中");
    assert(moving && moving->color == ca::Color::Text);
    int copies = 0;
    for (const auto &c : s.commands) copies += c.text == "見本の押下中" && c.bounds.x < ca::List::Rect[2];
    assert(copies == 1);
    r.Release(); r.Advance(150); s = r.Draw();
    assert(s.FindText("見本の押下中")->color == ca::Color::Sel::Shadow);
}

void DisabledAndViewport() {
    ItemDef defs[24];
    for (u16 n = 0; n < 24; ++n) {
        defs[n] = kMenuItems[Idx(MenuId::SampleAmount)];
        defs[n].parent = defs[n].first_child = kNoItem;
        defs[n].next = n < 23 ? n + 1 : kNoItem;
        defs[n].cond = {0, CondOp::Eq, -999};
    }
    Rig r(defs, 24); r.engine.Open(r.now); r.engine.Select(13); r.Frame(); r.Advance(400);
    auto s = r.Draw(); Budget(s);
    assert(!Part(s, "arrow_l") && !Part(s, "arrow_r"));
    int rows = 0, rules = 0;
    for (const auto &c : s.commands) {
        if (c.clipped) assert(c.clip.y + c.clip.h == 203);
        if (c.clipped && c.kind == Command::Text && c.bounds.x == ca::Row::X + ca::Row::Label[0]) ++rows;
        if (c.clipped && c.kind == Command::Pattern && c.text == "dash") { ++rules; assert(c.bounds.y < 203); }
        if (c.clipped) assert(c.bounds.y < 203);
    }
    assert(rows == 10 && rules == 9);
}
void ValueGap() {
    ItemDef def = kMenuItems[Idx(MenuId::SampleAmount)];
    def.label = "見本の名前を長く長く長く長くした行";
    def.parent = def.first_child = def.next = kNoItem; def.cond = {};
    def.format = Format::Decimal; def.def = 9999; def.min = 0; def.max = 99999;
    Rig r(&def, 1); r.Open(); const auto s = r.Draw(); Budget(s);
    const Command *label = nullptr, *value = s.FindText("9999");
    for (const auto &c : s.commands) if (c.kind == Command::Text && c.bounds.x == ca::Row::X + ca::Row::Label[0] && c.bounds.y == ca::Row::Top + ca::Row::Label[1]) label = &c;
    assert(label && value && Part(s, "arrow_l"));
    assert(label->bounds.x + label->bounds.w <= value->bounds.x + ca::Row::Value::ArrowLeft - ca::Row::Gap::Min);
}

void DeviceCorrections() {
    Rig r(kMenuItems, kMenuItemCount); Enter(r);
    const u16 flag = Idx(MenuId::SampleFlag);
    auto knob = [](const RecordingSurface &s) {
        for (const auto &c : s.commands) if (c.text == "switch.knob") return c.bounds.x;
        return -1;
    };
    const int off = knob(r.Draw());
    r.engine.SetValue(flag, 1); r.Frame(); const int start = knob(r.Draw());
    r.Advance(32); const auto fading = r.Draw();
    int wordAt = -1, knobAt = -1;
    for (unsigned n = 0; n < fading.commands.size(); ++n) {
        const auto &c = fading.commands[n];
        if (c.kind == Command::Text && c.bounds.y == ca::Row::Top + ca::Row::Label[1] && c.text == "OFF") {
            wordAt = n; assert((c.color >> 24) > 0 && (c.color >> 24) < 255);
            assert(c.bounds.x == ca::Row::X + ca::Row::W + ca::Row::Value::Right - ca::Row::Pill::Size[0] + ca::Row::Pill::Text[0] + (ca::Row::Pill::Text[2] - c.bounds.w) / 2);
        }
        if (c.text == "switch.knob" && knobAt < 0) knobAt = n;
    }
    assert(wordAt >= 0 && knobAt > wordAt);
    r.Advance(16); const auto middle = r.Draw(); const int mid = knob(middle);
    r.Advance(160); const int on = knob(r.Draw());
    assert(start == off && off < mid && mid < on);
    r.engine.SetValue(flag, 0); r.Frame();
    assert(knob(r.Draw()) == on); r.Advance(48);
    assert(off < knob(r.Draw()) && knob(r.Draw()) < on);
    r.engine.DiscardAll(); r.engine.RequestClose(r.now); r.Frame(0);
    auto closing = r.Draw();
    assert(Part(closing, "bar", ca::Bar::Rect[0], ca::Bar::Rect[1]));
    r.Advance(48); closing = r.Draw();
    for (const auto &c : closing.commands) if (c.text == "bar")
        assert(c.bounds.x == ca::Bar::Rect[0] && (c.color >> 24) > 0 && (c.color >> 24) < 255);
    r.Advance(256); closing = r.Draw();
    for (const auto &c : closing.commands) if (c.text == "window" && c.bounds.w == ca::List::Rect[2])
        assert(c.bounds.x + c.bounds.w <= 0);

    // 閉じた入力状態でも、画面内を退場中の字は新しい状態へフェードする。
    Rig leaving(kMenuItems, kMenuItemCount); Enter(leaving);
    leaving.engine.RequestClose(leaving.now); leaving.Frame(0);
    assert(leaving.engine.SetValue(flag, 1)); leaving.Frame(0);
    assert(leaving.Draw().HasText("OFF") && !leaving.Draw().HasText("ON"));
    leaving.Advance(80); const auto duringExit = leaving.Draw();
    assert(duringExit.HasText("ON"));
    const auto *newWord = duringExit.FindText("ON");
    assert((newWord->color >> 24) > 0 && (newWord->color >> 24) < 255);

    NoticeQueue q; Notice a{}; NoticeExecuted(a, "見本のスタンプ");
    q.Add(a, 0); RecordingSurface initial; q.Draw(initial, 500);
    const int oldY = initial.FindText("ACTION")->bounds.y;
    q.Add(a, 600); RecordingSurface beginning, halfway, end;
    q.Draw(beginning, 600); q.Draw(halfway, 780); q.Draw(end, 960);
    // 新しい通知の次に、古い通知が描かれる。
    auto lastY = [](const RecordingSurface &s) {
        int y = 0;
        for (const auto &c : s.commands) if (c.kind == Command::Text && c.text == "ACTION") y = c.bounds.y;
        return y;
    };
    assert(lastY(beginning) == oldY && lastY(end) < lastY(halfway) && lastY(halfway) < oldY);
    for (int i = 0; i < 8; ++i) q.Add(a, 1000 + i * 40);
    RecordingSurface seven; q.Draw(seven, 1800); Budget(seven);
    int windows = 0;
    for (const auto &c : seven.commands) if (c.text == "notice.window" && c.kind == Command::Slice) {
        ++windows; assert(c.bounds.y >= ca::Notice::Top && c.bounds.y + c.bounds.h <= ca::Notice::Bottom[0]);
    }
    assert(windows == 7); // 退場の完了後も、新しい7件は積み替えを待たずに描かれる。

    NoticeQueue overflow;
    for (int i = 0; i < 7; ++i) {
        Notice numbered{};
        std::snprintf(numbered.title, sizeof(numbered.title), "N%d", i + 1);
        std::snprintf(numbered.message, sizeof(numbered.message), "message %d", i + 1);
        overflow.Add(numbered, i * 200);
        RecordingSurface placed; overflow.Draw(placed, i * 200);
    }
    Notice eighth{}; std::snprintf(eighth.title, sizeof(eighth.title), "N8");
    std::snprintf(eighth.message, sizeof(eighth.message), "message 8");
    overflow.Add(eighth, 1400);
    RecordingSurface early, midway, finished;
    overflow.Draw(early, 1440); overflow.Draw(midway, 1520); overflow.Draw(finished, 1760);
    Budget(early); Budget(midway); Budget(finished);
    assert(early.FindText("N1") && midway.FindText("N1") && !finished.FindText("N1"));
    assert(early.FindText("N1")->bounds.x < midway.FindText("N1")->bounds.x);
    assert((early.FindText("N1")->color >> 24) > (midway.FindText("N1")->color >> 24));
    assert(early.FindText("N2")->bounds.y > midway.FindText("N2")->bounds.y);

    NoticeQueue timed; timed.Add(eighth, 0);
    RecordingSurface normalEarly, normalLate;
    timed.Draw(normalEarly, 3000); timed.Draw(normalLate, 3120);
    assert(normalEarly.FindText("N8") && normalLate.FindText("N8"));
    assert(normalEarly.FindText("N8")->bounds.x < normalLate.FindText("N8")->bounds.x);
    assert((normalEarly.FindText("N8")->color >> 24) > (normalLate.FindText("N8")->color >> 24));

    Rig folders(kMenuItems, kMenuItemCount);
    assert(folders.engine.BindAll(sample::kBindings, sample::kBindingCount));
    folders.Open(); folders.Hold(key::A); folders.Release();
    auto enteringFolder = folders.Draw(); Budget(enteringFolder);
    assert(enteringFolder.HasText("見本のフラグ") && enteringFolder.HasText("見本"));
    folders.Advance(64); folders.Hold(key::B); folders.Release();
    auto reversingFolder = folders.Draw(); Budget(reversingFolder);
    assert(reversingFolder.HasText("見本のフラグ") && reversingFolder.HasText("見本"));
    folders.Advance(240); assert(folders.engine.Depth() == 0 && !folders.Draw().HasText("見本のフラグ"));
}

void FolderViewport() {
    Rig r(kMenuItems, kMenuItemCount);
    assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount));
    r.Open();
    unsigned frames = 0, moving_switches = 0, crossing_edges = 0;
    auto check = [&] {
        const auto s = r.Draw();
        std::size_t last_row = 0, finger = 0;
        for (std::size_t i = 0; i < s.commands.size(); ++i) {
            const auto &c = s.commands[i];
            if (c.text == "finger") { finger = i; assert(!c.clipped); }
            if (!c.clipped) continue;
            last_row = i;
            assert(c.clip.x == ca::Row::Clip::X[0] && c.clip.w == ca::Row::Clip::X[1] - ca::Row::Clip::X[0]);
            assert(c.clip.y == ca::Row::Top + ca::Hotkey::Mark::SelectedOffset[1]);
            assert(c.clip.y + c.clip.h == ca::Row::Top + (r.shell.panel().Rows() - 1) * ca::Row::Pitch + ca::Row::H);
            crossing_edges += c.bounds.x < c.clip.x || c.bounds.x + c.bounds.w > c.clip.x + c.clip.w;
            if (c.text != "switch.track" || c.bounds.y != ca::Row::Top + ca::Row::Pill::Y) continue;
            // 新しい選択行のスイッチと帯は、横移動中も同じ相対位置を保つ。
            const int band_x = c.bounds.x - (ca::Row::W + ca::Row::Value::Right - ca::Row::Pill::Size[0]);
            assert(Part(s, "selrim", band_x));
            moving_switches += band_x != ca::Row::X;
        }
        assert(finger > last_row);
        ++frames;
    };
    r.Hold(key::A); r.Release();
    for (unsigned t = 0; t < 224; t += 16) { check(); r.Frame(); }
    r.Hold(key::B); r.Release();
    for (unsigned t = 0; t < 224; t += 16) { check(); r.Frame(); }
    r.Hold(key::A); r.Release(); r.Advance(48); r.Hold(key::B); r.Release();
    for (unsigned t = 0; t < 224; t += 16) { check(); r.Frame(); }
    assert(moving_switches && crossing_edges);
    std::printf("フォルダの表示範囲と帯: %u コマ、切り抜き・指の前後・帯とスイッチの相対位置を確認\n", frames);
}

void NoticeIncomingRects() {
    auto notice = [](int number) {
        Notice n{};
        std::snprintf(n.title, sizeof(n.title), "N%d", number);
        std::snprintf(n.message, sizeof(n.message), "message %d", number);
        return n;
    };
    unsigned frames = 0;
    for (const bool menu_open : {false, true})
    for (const u32 first_draw_delay : {0u, 80u}) {
        NoticeQueue q;
        for (int n = 1; n <= 7; ++n) {
            q.Add(notice(n), (n - 1) * 200);
            RecordingSurface placed; q.Draw(placed, (n - 1) * 200, menu_open);
        }
        const u32 added = 1400, first_draw = added + first_draw_delay;
        q.Add(notice(8), added);
        NoticeQueue single; single.Add(notice(8), added);
        for (u32 elapsed = 0; elapsed <= timing::kNoticeEnterMs; ++elapsed) {
            RecordingSurface s, reference;
            q.Draw(s, first_draw + elapsed, menu_open);
            single.Draw(reference, first_draw + elapsed, menu_open);
            Budget(s);
            Rect incoming{}, current{};
            int windows = 0;
            for (const auto &c : s.commands) {
                if (c.kind == Command::Slice && c.text == "notice.window") { current = c.bounds; ++windows; }
                if (c.kind == Command::Text && c.text == "N8") incoming = current;
            }
            // 追加直後から最下段に描き、通常の入りと同じ曲線で右から入る。
            // 起点ちょうどのx=400も通常どおり。その次の1 msから画面内に入る。
            assert(incoming.w && incoming.y == ca::Notice::Bottom[menu_open ? 0 : 1] - incoming.h);
            assert(s.FindText("N8")->bounds.x == reference.FindText("N8")->bounds.x);
            if (first_draw + elapsed > added) assert(incoming.x < s.Width());
            assert(windows <= 8);
            ++frames;
        }
    }
    std::printf("あふれの入り: %u コマ、最下段の待ちなし・通常と同じ入り・最大8件を確認\n", frames);
}

void NoticeBurst() {
    auto notice = [](int number) {
        Notice n{};
        std::snprintf(n.title, sizeof(n.title), "N%d", number);
        std::snprintf(n.message, sizeof(n.message), "message %d", number);
        return n;
    };
    unsigned frames = 0;
    // 16件の一括追加、待機上限を越す追加、時計の周回、描画が間に合わない場合。
    for (const int burst : {16, 21})
    for (const u32 base : {0u, 0u - 1600u})
    for (const u32 frame_ms : {1u, 67u}) {
        NoticeQueue q;
        for (int n = 1; n <= 7; ++n) {
            const u32 at = base + (n - 1) * 200;
            q.Add(notice(n), at);
            RecordingSurface s; q.Draw(s, at);
        }
        const u32 added = base + 1400;
        for (int n = 8; n < 8 + burst; ++n) q.Add(notice(n), added);
        // 最初の1件は即時、残りは最大16件を先着順に保持する。
        const int accepted = std::min(burst, 17);
        for (u32 elapsed = 0; elapsed <= 1400; elapsed += frame_ms) {
            const u32 now = added + elapsed;
            RecordingSurface s; q.Draw(s, now); Budget(s);
            const int newest = 8 + std::min(int(elapsed / timing::kNoticeSpawnMs), accepted - 1);
            std::vector<int> titles;
            int windows = 0;
            for (const auto &c : s.commands) {
                if (c.kind == Command::Slice && c.text == "notice.window") ++windows;
                if (c.kind != Command::Text || c.text.empty() || c.text[0] != 'N') continue;
                int number = 0;
                assert(std::sscanf(c.text.c_str(), "N%d", &number) == 1);
                titles.push_back(number);
                // 前の退場は次の押し出しで消え、未来の通知はまだ描かれない。
                assert(number >= newest - 7 && number <= newest);
                if (number >= 8 && number > newest - 7) {
                    NoticeQueue single;
                    single.Add(notice(number), added + (number - 8) * timing::kNoticeSpawnMs);
                    RecordingSurface reference; single.Draw(reference, now);
                    assert(c.bounds.x == reference.FindText(c.text)->bounds.x);
                }
            }
            assert(windows <= 8 && windows == int(titles.size()));
            for (int n = newest - 6; n <= newest; ++n)
                assert(std::find(titles.begin(), titles.end(), n) != titles.end());
            if (elapsed <= (accepted - 1) * timing::kNoticeSpawnMs) {
                assert(windows == 8);
                assert(titles.front() == newest - 7); // 新しく押し出した物だけが退場枠にある。
                assert(titles[1] == newest); // 最新の通知が最下段から入る。
            }
            ++frames;
        }
        assert(!q.Alive(added + (accepted - 1) * timing::kNoticeSpawnMs +
                        timing::kNoticeEnterMs + timing::kNoticeHoldMs + timing::kNoticeExitMs));
    }
    // 次のAddが来た時も、先に順番が来ていた通知を追い越さない。
    NoticeQueue q;
    q.Add(notice(1), 1000); q.Add(notice(2), 1000); q.Add(notice(3), 1000);
    q.Add(notice(4), 1050);
    RecordingSurface before, after;
    q.Draw(before, 1119); q.Draw(after, 1120);
    assert(before.HasText("N3") && !before.HasText("N4") && after.HasText("N4"));
    std::printf("通知の一括追加: %u コマ、40 ms順・退場の置換・最大8件・待機上限・時計の周回を確認\n", frames);
}
}
void InputDemand() {
    namespace block = gohan::core::input_block;
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount);
    assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount));
    const auto want = [&] { assert(r.shell.InputDemand() == (block::Claim{block::group::Buttons, 0})); };
    const auto empty = [&] { assert(r.shell.InputDemand() == block::Claim{}); };
    empty();
    // 開く動きが始まる時点で要求する。タッチ・スライドパッド・押し切りは要求しない。
    r.shell.Toggle(r.now); want();
    r.Frame(); r.Advance(400); want();
    assert(r.engine.SetValue(Idx(MenuId::SampleFlag), 1));
    assert(!r.engine.RequestClose(r.now));
    assert(r.engine.Dialog() == DialogKind::Close); want();
    r.Tap(key::B); want();
    r.engine.DiscardAll();
    assert(r.engine.RequestClose(r.now)); empty();
    r.Frame(0); assert(r.shell.NeedsDraw(r.now)); empty(); // 退場中の描画は要求にしない。
    r.Advance(500); empty();
    // 閉じたままホットキーで確認を開く場合も要求する。
    r.Tap(kMenuItems[Idx(MenuId::SampleStamp)].hotkey);
    assert(!r.engine.Visible() && r.engine.Dialog() == DialogKind::Action); want();
    r.Tap(key::B); empty();
    assert(r.shell.NeedsDraw(r.now)); // 通知・確認の退場も遮断しない。
}
// 外のメニュー（CTRPF）が閉じた直後など、押したままのボタンが新しい押下に見える時は、離すまで使わない。
void IgnoreHeld() {
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount);
    assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount));
    // 閉じた SELECT が押されたまま再開しても、メニューは開閉しない。離して押し直せば開く。
    r.shell.IgnoreHeld(key::Select);
    r.Hold(key::Select); r.Advance(200);
    assert(!r.engine.Visible());
    r.Release(); assert(!r.engine.Visible());
    r.Open(); assert(r.engine.Visible() && r.engine.Depth() == 0);
    // 開いている間も同じ。押したままの A はフォルダに入らず、離して押し直せば入る。
    r.shell.IgnoreHeld(key::A);
    r.Hold(key::A); r.Advance(200);
    assert(r.engine.Depth() == 0);
    r.Release(); r.Hold(key::A); r.Release(); r.Advance(400);
    assert(r.engine.Depth() == 1);
    // 無視するのは、その時に押されていたボタンだけ。ほかのボタンは使える。
    r.Tap(key::B); r.Advance(400);
    assert(r.engine.Depth() == 0);
    r.in.held = key::B; r.shell.IgnoreHeld(key::B); r.Frame();
    r.Hold(key::B | key::A); r.Advance(400);
    assert(r.engine.Depth() == 1);
    r.Release(); r.Advance(200);
    // 無視は押している間だけ。離した次の押下は使える。
    r.Tap(key::B); r.Advance(400); assert(r.engine.Depth() == 0);
    // 無視が残っていても、押されていない間は何も起きず、後の押下に影響しない。
    r.shell.IgnoreHeld(key::Select);
    r.Release(); r.Advance(100);
    r.Tap(key::Select); r.Advance(400);
    assert(!r.engine.Visible());
    // 無視中の十字上も、SELECT+十字上（CTRPF のメニューを開く操作）の判定では押されている物として見る。
    // 自前のメニューは開かない。十字上を離した後の SELECT は普通に開く。
    r.in.held = key::Up; r.shell.IgnoreHeld(key::Up); r.Frame();
    r.Hold(key::Up | key::Select); r.Advance(100);
    assert(!r.engine.Visible());
    r.Release(); r.Tap(key::Select); r.Advance(400);
    assert(r.engine.Visible());
}

// 取り消しの写しが退場している間に新しい確認が出たら、古い写しは出さない。
void CancelCopyYields() {
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount); assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount)); Enter(r);
    assert(r.engine.SetValue(Idx(MenuId::SampleFlag), 1));
    r.Hold(key::X); r.Advance(100); r.Advance(300); r.Advance(300); r.Release(); r.Advance(200);
    assert(r.engine.Dialog() == DialogKind::ApplyAll);
    r.Tap(key::B); assert(!r.engine.DialogYes());
    r.Tap(key::Select); assert(r.engine.Dialog() == DialogKind::Close); // 退場の途中に新しい確認
    r.Tap(key::A); auto s = r.Draw(); Budget(s);                        // はい
    assert(!r.engine.Visible() && !s.HasText("全ての変更を") && s.HasText("変更を適用しますか？"));
}

// 閉じる途中のスクロールも固定し、開き直す時に選択と表示範囲を復元する。
void ReopenViewport() {
    ItemDef defs[26]{};
    for (u16 n = 0; n < 26; ++n) {
        auto &d = defs[n];
        d.key = "keep"; d.label = "見本"; d.desc = "説明";
        d.control = n == 0 || n == 25 ? Control::Folder : Control::Toggle;
        d.parent = n > 0 && n < 25 ? 0 : kNoItem;
        d.first_child = n == 0 ? 1 : kNoItem;
        d.next = n == 0 ? 25 : n < 24 ? n + 1 : kNoItem;
        d.dev = n >= 16 && n < 25;
    }
    Rig r(defs, 26); r.engine.SetDevVisible(true); Enter(r);
    assert(r.engine.Select(14)); r.Frame(0); r.Frame(32);
    const float start = r.shell.panel().ViewStart(r.now);
    assert(start > 4.f && start < 8.f); // 中央へ向かう途中。再計算では同じ位置にならない。
    r.Frame(0, true); assert(!r.engine.Visible());
    r.Advance(500);
    assert(r.shell.panel().ViewStart(r.now) == start);
    r.Open(); Budget(r.Draw());
    assert(r.engine.Folder() == 0 && r.engine.Selected() == 14);
    assert(r.shell.panel().ViewStart(r.now) == start);
    // 退場が終わる前の反転も同じ表示範囲から始める。
    r.Frame(0, true); r.Frame(32); r.Frame(0, true);
    assert(r.shell.panel().ViewStart(r.now) == start);
    r.Advance(400);
    // 表示項目が減った時はスクロールの上限へ寄せる。
    assert(r.engine.Select(24)); r.Frame(); r.Advance(200);
    r.Frame(0, true); r.engine.SetDevVisible(false); r.Advance(500); r.Open();
    assert(r.engine.Selected() == 15 && r.shell.panel().Count() == 15);
    assert(r.shell.panel().ViewStart(r.now) <= r.shell.panel().MaxViewStart());
    // 行数が変わっても選択が画面内に入る。
    Panel resized; Reorder idle;
    resized.Sync(r.engine, r.now, idle); resized.SetRows(4, r.now);
    const float view = resized.ViewStart(r.now);
    assert(view <= 14 && 14 < view + resized.Rows());
    assert(r.engine.RequestClose(r.now)); resized.Sync(r.engine, r.now, idle);
    resized.SetRows(2, r.now); r.engine.Open(r.now); resized.Sync(r.engine, r.now, idle);
    assert(resized.ViewStart(r.now) <= 14 && 14 < resized.ViewStart(r.now) + resized.Rows());
    r.Tap(key::B); assert(r.engine.Selected() == 0);
    r.Advance(400); r.Frame(0, true); r.Advance(400); r.Open();
    assert(r.engine.Depth() == 0 && r.engine.Selected() == 0);
}

// B、キャンセルの A、実行の A は操作案内を保ったまま同じ位相で退場する。
void DialogExitHints() {
    unsigned frames = 0;
    for (bool menu_open : {false, true}) for (unsigned answer = 0; answer < 3; ++answer) {
        sample::Get() = sample::State{};
        Rig r(kMenuItems, kMenuItemCount);
        assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount));
        if (menu_open) {
            Enter(r); assert(r.engine.SetValue(Idx(MenuId::SampleFlag), 1));
            r.Hold(key::X); r.Advance(timing::kHoldMs); r.Release();
        } else r.Tap(kMenuItems[Idx(MenuId::SampleStamp)].hotkey);
        assert(r.engine.Dialog() != DialogKind::None); r.Advance(200);
        if (answer == 1) r.Tap(key::Right);
        r.Hold(answer == 0 ? key::B : key::A);
        const u32 closed = r.now;
        assert(r.engine.Dialog() == DialogKind::None);
        for (u32 elapsed = 0; elapsed <= timing::kSelectionMoveMs + timing::kDialogMs; ++elapsed) {
            r.Frame(elapsed ? 1 : 0);
            const auto s = r.Draw(); Budget(s);
            const auto *hint = s.FindText("選ぶ");
            const auto *title = s.FindText("確認");
            const auto footer = [&](const char *word) {
                return std::any_of(s.commands.begin(), s.commands.end(), [&](const Command &c) {
                    return c.kind == Command::Text && c.text == word && c.bounds.y == ca::Bar::Rect[1] + ca::Bar::Changed[1];
                });
            };
            assert(r.now == closed + elapsed);
            if (elapsed < timing::kSelectionMoveMs + timing::kDialogMs) {
                // 最後の数 ms は 8bit の不透明度が 0 に丸まるので、同時に消えればよい。
                assert(bool(hint) == bool(title));
                if (hint && title) {
                    assert((hint->color >> 24) == (title->color >> 24));
                    assert(!footer("戻る") && !footer("キー") && !footer("1変更") && !footer("0変更"));
                }
            } else {
                assert(!hint && !title);
                if (menu_open) assert(footer("戻る"));
                else assert(!Part(s, "bar") && !footer("戻る") && !footer("キー"));
            }
            ++frames;
        }
        if (menu_open) assert(r.engine.Applied(Idx(MenuId::SampleFlag)) == (answer == 2 ? 1 : 0));
        else assert(sample::Get().stamps == (answer == 2 ? 1u : 0u));
    }
    std::printf("確認の退場中の操作案内: %u コマ、内容・不透明度・消える時刻を確認\n", frames);
}
// 設定画面（START）は一覧から開き、もう一度の START で閉じて一覧の元の位置へ戻る（細かい規則は test_menu_settings.cpp）。
void StartOpensAndClosesSettings() {
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount);
    assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount));
    r.engine.BindSettings({Idx(kSettingsRoot), Idx(MenuId::SettingsKeepErase), Idx(MenuId::SettingsKeepToggles),
                           Idx(MenuId::SettingsPressThrough)});
    Enter(r);
    const auto selected = r.engine.Selected();
    r.Tap(key::Start);
    r.Advance(400);
    assert(r.engine.InSettings() && r.engine.Depth() == 0 && r.engine.Folder() == static_cast<u16>(kSettingsRoot));
    assert(r.engine.Ui().kind == UiKind::None && !r.shell.Modal());
    r.Tap(key::Start);
    r.Advance(400);
    assert(!r.engine.InSettings() && r.engine.Selected() == selected && r.engine.Depth() == 1);
    r.Tap(key::Select); assert(!r.engine.Visible());
    r.Open(); assert(r.engine.Visible() && r.engine.Selected() == selected);
}
// 行の印（D.12.2・D.12.3）。鍵の位置と色、◀ ▶ の出る行、お気に入りの行を、描いた指示で確かめる。
bool SpriteAt(const RecordingSurface &s, const char *name, int x, int y, u32 color) {
    for (const auto &c : s.commands)
        if (c.kind == Command::Sprite && c.text == name && c.bounds.x == x && c.bounds.y == y && c.color == color) return true;
    return false;
}
int CountSpritesAtY(const RecordingSurface &s, const char *name, int y) {
    int n = 0;
    for (const auto &c : s.commands) n += c.kind == Command::Sprite && c.text == name && c.bounds.y == y;
    return n;
}
bool FillAt(const RecordingSurface &s, int x, int y, int w, int h, u32 color) {
    for (const auto &c : s.commands)
        if (c.kind == Command::Fill && c.bounds.x == x && c.bounds.y == y && c.bounds.w == w && c.bounds.h == h && c.color == color) return true;
    return false;
}
// 字の列のうち左端（影を除く、いちばん左の字）の x。無ければ大きな値。
int TextLeft(const RecordingSurface &s, const char *text) {
    int left = 1 << 30;
    for (const auto &c : s.commands) if (c.kind == Command::Text && c.text == text) left = std::min(left, c.bounds.x);
    return left;
}
const Command *TextAt(const RecordingSurface &s, const char *text, int x, int y) {
    for (const auto &c : s.commands)
        if (c.kind == Command::Text && c.text == text && c.bounds.x == x && c.bounds.y == y) return &c;
    return nullptr;
}
bool ReadMoney(gohan::menu::s32 *value) { *value = 48210; return true; }
// 根の項目（親も子も無い）。続きは呼び出す側で next に入れる。
void Root(gohan::menu::ItemDef &d) { d.parent = d.first_child = d.next = gohan::menu::kNoItem; }
gohan::menu::Result WriteMoney(gohan::menu::s32) { return gohan::menu::Result::Ok; }
void RowMarks() {
    namespace menu = gohan::menu;
    const int top = ca::Row::Top, left = ca::Row::X;
    // 固定した値: 選んだ時は白い鍵・影・◀、名前は鍵の左 − Gap::Min まで。選んでいない時は値の左 − 8 で Locked。
    menu::ItemDef money[2]{};
    Root(money[0]); Root(money[1]);
    money[0].key = "money"; money[0].label = "所持金"; money[0].desc = "持っているお金です。";
    money[0].control = menu::Control::Number; money[0].behavior = menu::Behavior::Value; money[0].source = menu::Source::Game;
    money[0].lockable = true; money[0].format = menu::Format::Decimal; money[0].def = 48210;
    money[0].min = 0; money[0].max = 99999; money[0].step = 1; money[0].next = 1;
    money[1].key = "other"; money[1].label = "貯金"; money[1].desc = "貯めています。";
    money[1].control = menu::Control::Number; money[1].behavior = menu::Behavior::Value; money[1].source = menu::Source::Setting;
    money[1].format = menu::Format::Decimal; money[1].def = 5; money[1].min = 0; money[1].max = 99; money[1].step = 1;
    menu::Bound bound{};
    bound.item = 0; bound.behavior = menu::Behavior::Value; bound.source = menu::Source::Game;
    bound.game.read = ReadMoney; bound.game.write = WriteMoney;
    Rig r(money, 2);
    assert(r.engine.Bind(bound));
    r.Open();
    assert(r.engine.SetFixed(0, true, r.now));
    r.Frame();
    auto s = r.Draw(); Budget(s);
    const int vx = TextLeft(s, "48210");
    assert(vx < (1 << 30));
    const int lx = vx + ca::Row::Value::ArrowLeft - 2 - ca::Row::Lock::Mark[2];
    assert(lx == vx - 13);
    assert(SpriteAt(s, "lock", lx, top + ca::Row::Lock::Mark[1], 0xFFFFFFFFu));
    assert(SpriteAt(s, "lock", lx + 1, top + ca::Row::Lock::Mark[1] + 1, ca::Color::Sel::Shadow));
    assert(s.HasText("固定中: 外すまでこの値を保ちます"));
    assert(Part(s, "arrow_l") && Part(s, "arrow_r"));
    const Command *name = TextAt(s, "所持金", left + ca::Row::Label[0], top + ca::Row::Label[1]);
    assert(name && name->bounds.x + name->bounds.w <= lx - ca::Row::Gap::Min);
    // 選んでいない時: 鍵は値の左 − 8、Locked の色、◀ は出さない。
    r.engine.Select(1); r.Advance(400);
    s = r.Draw(); Budget(s);
    const int ux = TextLeft(s, "48210");
    assert(SpriteAt(s, "lock", ux - 8, top + ca::Row::Lock::Mark[1], ca::Color::Locked));
    assert(CountSpritesAtY(s, "arrow_l", top + ca::Row::Value::ArrowRight[1]) == 0);
    // ◀ ▶ は選択中の数値・スライダー・選択の行だけ。複数選択とキーの行には出ない。
    const char *const kChoices[] = {"自由", "マス単位"};
    const char *const kMany[] = {"A", "B", "X"};
    struct Case { const char *label; menu::Control control; menu::s32 value; bool arrows; };
    const Case cases[] = {{"数", menu::Control::Number, 5, true}, {"選ぶ", menu::Control::Select, 0, true},
                          {"複数", menu::Control::Multiselect, 1, false}, {"キー", menu::Control::Key, menu::key::A, false}};
    for (const Case &c : cases) {
        menu::ItemDef d{};
        Root(d);
        d.key = c.label; d.label = c.label; d.desc = "見本です。";
        d.control = c.control; d.behavior = menu::Behavior::Value; d.source = menu::Source::Setting; d.persist = true;
        d.format = menu::Format::Decimal; d.def = c.value; d.min = 0; d.max = c.control == menu::Control::Multiselect ? 7 : 99; d.step = 1;
        d.options = c.control == menu::Control::Select ? kChoices : kMany;
        d.option_count = c.control == menu::Control::Select ? 2 : 3;
        Rig one(&d, 1);
        one.Open();
        const auto row = one.Draw(); Budget(row);
        assert(Part(row, "arrow_l") == c.arrows && Part(row, "arrow_r") == c.arrows);
    }
    // トグル: 固定した ON は鍵がスイッチの左 − 8（白・影）、説明は ON の文。OFF で固定すると OFF の文。
    menu::ItemDef wall{};
    Root(wall);
    wall.key = "wall"; wall.label = "壁を通り抜ける"; wall.desc = "壁や木を通り抜けて歩けます。";
    wall.control = menu::Control::Toggle; wall.behavior = menu::Behavior::State; wall.source = menu::Source::None; wall.persist = true;
    const int switch_x = left + ca::Row::W + ca::Row::Value::Right - ca::Row::Pill::Size[0];
    for (const int on : {1, 0}) {
        Rig t(&wall, 1);
        t.Open();
        assert(t.engine.SetValue(0, on));
        assert(t.engine.SetFixed(0, true, t.now));
        t.Frame();
        const auto toggle = t.Draw(); Budget(toggle);
        assert(Part(toggle, "switch.track", switch_x, top + ca::Row::Pill::Y));
        assert(SpriteAt(toggle, "lock", switch_x - 8, top + ca::Row::Lock::Mark[1], 0xFFFFFFFFu));
        assert(SpriteAt(toggle, "lock", switch_x - 7, top + ca::Row::Lock::Mark[1] + 1, ca::Color::Sel::Shadow));
        assert(toggle.HasText(on ? "固定中: 外すまでONのままです" : "固定中: 外すまでOFFのままです"));
    }
    // お気に入り: 金の淡い地・星・件数・chevron、下の区切りは金の高さ 1 の塗り。選んだ時は地を描かず白い星と影。
    menu::ItemDef fav[2]{};
    Root(fav[0]); Root(fav[1]);
    fav[0].key = "number"; fav[0].label = "数"; fav[0].desc = "見本です。";
    fav[0].control = menu::Control::Number; fav[0].behavior = menu::Behavior::Value; fav[0].source = menu::Source::Setting;
    fav[0].format = menu::Format::Decimal; fav[0].def = 5; fav[0].min = 0; fav[0].max = 99; fav[0].step = 1; fav[0].next = 1;
    fav[1].key = "folder"; fav[1].label = "フォルダ"; fav[1].desc = "見本です。";
    fav[1].control = menu::Control::Folder;
    Rig f(fav, 2);
    f.engine.SetFavorite(0, true);
    f.Open();
    const int star_x = left + ca::Fav::Row::Star[0], star_y = top + ca::Fav::Row::Star[1];
    const int fill_x = left + ca::Fav::Row::Fill[0], fill_y = top + ca::Fav::Row::Fill[1];
    const int fill_w = ca::Row::W + ca::Fav::Row::Fill[2], fill_h = ca::Fav::Row::Fill[3];
    f.engine.Select(1); f.Advance(400);
    auto fs = f.Draw(); Budget(fs);
    assert(fs.HasText("お気に入り") && fs.HasText("1件") && Part(fs, "star", star_x, star_y) && Part(fs, "chevron"));
    assert(FillAt(fs, fill_x, fill_y, fill_w, fill_h, ca::Color::Fav::Fill));
    assert(FillAt(fs, ca::Row::Rule[0], top + ca::Row::H + ca::Row::Rule[2], ca::Row::Rule[1] - ca::Row::Rule[0] + 1, 1, ca::Color::Fav::Rule));
    f.engine.Select(menu::kFavoritesFolder); f.Advance(400);
    fs = f.Draw(); Budget(fs);
    assert(!FillAt(fs, fill_x, fill_y, fill_w, fill_h, ca::Color::Fav::Fill));
    assert(SpriteAt(fs, "star.white", star_x, star_y, 0xFFFFFFFFu));
    assert(SpriteAt(fs, "star.white", star_x + 1, star_y + 1, ca::Color::Sel::Shadow));
}

// 重なりの順（D.12.1・2.4 の K1）: 通知の字と箱は、確認の窓の字と箱より先に描く。確認の窓は通知の上。
void DialogAboveNotice() {
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount); assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount)); Enter(r);
    Notice notice{};
    std::snprintf(notice.title, sizeof(notice.title), "%s", "通知の見本");
    std::snprintf(notice.message, sizeof(notice.message), "%s", "確認の窓の下に出る");
    r.shell.Notify(notice, r.now);
    r.Advance(400);
    assert(r.engine.SetValue(Idx(MenuId::SampleFlag), 1));
    r.Tap(key::Select); // 変更が残っているので、閉じる確認を出す
    r.Advance(400);
    assert(r.engine.Dialog() == DialogKind::Close);
    const RecordingSurface s = r.Draw(); Budget(s);
    int notice_text = -1, notice_box = -1, question = -1, window = -1;
    for (std::size_t i = 0; i < s.commands.size(); ++i) {
        const Command &c = s.commands[i];
        if (c.kind == Command::Text && c.text == "通知の見本" && notice_text < 0) notice_text = int(i);
        if (c.kind == Command::Slice && c.text == "notice.window" && c.bounds.x == 246 && notice_box < 0) notice_box = int(i);
        if (c.kind == Command::Text && c.text == "変更を適用しますか？") question = int(i);
        if (c.kind == Command::Slice && c.text == "notice.window" && c.bounds.x == 106) window = int(i);
    }
    assert(notice_text >= 0 && notice_box >= 0 && question >= 0 && window >= 0);
    assert(question > notice_text && window > notice_box); // 確認の窓の字と箱は、通知より後に描く
}

// 行の間の破線は選択の帯より先に描く（D.2・2.4 の K2）。選択が行の間を動く途中も、破線は帯の下に隠れる。
void RuleBelowSelectionBand() {
    sample::Get() = sample::State{};
    Rig r(kMenuItems, kMenuItemCount); assert(r.engine.BindAll(sample::kBindings, sample::kBindingCount)); Enter(r);
    r.Tap(key::Down); // 次の行へ動き始める（選択の帯は途中）
    r.Advance(32);
    const RecordingSurface s = r.Draw(); Budget(s);
    int last_rule = -1, band = -1, rules = 0;
    for (std::size_t i = 0; i < s.commands.size(); ++i) {
        const Command &c = s.commands[i];
        // 行の破線は一覧の中（x < 236）。説明の窓の破線は後に描くので数えない。
        if (c.kind == Command::Pattern && c.text == "dash" && c.bounds.x < 236) { last_rule = int(i); ++rules; }
        if (c.kind == Command::Slice && c.text == "selrim" && band < 0) band = int(i);
    }
    assert(rules >= 2 && band >= 0 && last_rule < band);
}

int main() { StartOpensAndClosesSettings(); DialogAboveNotice(); RuleBelowSelectionBand(); Scene(); DialogAndHold(); CancelCopyYields(); DialogExitHints(); ReopenViewport(); Notification(); TrimRules(); SpacingAndSelection(); DisabledAndViewport(); ValueGap(); DeviceCorrections(); FolderViewport(); NoticeIncomingRects(); NoticeBurst(); InputDemand(); IgnoreHeld(); RowMarks(); std::puts("menu shell: ok"); }
