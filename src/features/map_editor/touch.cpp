#include "features/map_editor/touch.hpp"

namespace gohan::features::map_editor {
using rules::Cell;
using rules::Mode;
using rules::View;

void Touch::Reset() { *this = Touch{}; }

void Touch::Release() {
    down_ = false;
    finger_valid_ = false;
    kind_ = Kind::None;
    last_ = {-1, -1};
    progress_ = -1.0f;
}

// マスを 1 つ通った（盤面の番号）。直前と同じマスは飛ばす。盤面の外は −1 として覚える。
void Touch::Visit(const Input &in, int cx, int cy, World &w) {
    const bool inside = cx >= 0 && cy >= 0 && cx < View && cy < View;
    const Cell t = inside ? Cell{in.vx + cx, in.vy + cy} : Cell{-1, -1};
    if (t == last_) return;
    last_ = t;
    if (!inside) return;
    if (kind_ == Kind::Paint) w.Place(t.x, t.y);
    else if (kind_ == Kind::Erase) w.Erase(t.x, t.y);
}
// 直前の点 → 今の点の線がまたぐマスを、通る順に全部。
void Touch::TraceTo(const Input &in, World &w) {
    float ax, ay, bx, by;
    rules::TileCoord(in.origin, last_px_, last_py_, ax, ay);
    rules::TileCoord(in.origin, in.px, in.py, bx, by);
    Cell cells[rules::TraceSteps + 1];
    const unsigned n = rules::Trace(ax, ay, bx, by, cells, rules::TraceSteps + 1);
    for (unsigned i = 0; i < n; ++i) Visit(in, cells[i].x, cells[i].y, w);
}

void Touch::CancelSelection(World &w) {
    if (selected_) w.Sound(sound::SelectOff);
    selected_ = false;
}
bool Touch::ShownSelection(rules::Rect &r) const {
    if (kind_ == Kind::SelDrag) return rules::RectFromGrid(grid0_, grid1_, r);
    r = selection_;
    return selected_;
}
bool Touch::Frame(Cell &a, Cell &b, bool &markers) const {
    if (kind_ == Kind::SelDrag) { a = grid0_; b = grid1_; markers = true; return true; }
    if (!selected_) return false;
    a = {selection_.x0, selection_.y0};
    b = {selection_.x1 + 1, selection_.y1 + 1};
    markers = false;
    return true;
}

void Touch::SelectPress(const Input &in, bool inside, Cell t, World &w) {
    if (!inside) { // 盤面の外: 名前を隠して選択を解く
        w.HideName();
        CancelSelection(w);
        kind_ = Kind::Ignore;
        return;
    }
    sel_start_ = t;
    if (Selected(t.x, t.y)) { kind_ = Kind::SelPendIn; return; } // 範囲の中（一覧・持ち上げは後の段）
    CancelSelection(w); // 範囲の外を押した = 前の選択を解く
    grid0_ = grid1_ = rules::GridAt(in.origin, in.vx, in.vy, in.px, in.py);
    kind_ = Kind::SelPendOut;
}
void Touch::SelectMove(const Input &in, World &w) {
    if (kind_ == Kind::SelPendOut) {
        Cell t;
        if (!rules::TouchTile(in.origin, in.vx, in.vy, in.px, in.py, t) || !(t == sel_start_)) {
            w.HideName(); // マスを出たら範囲を引く
            kind_ = Kind::SelDrag;
            w.Sound(sound::RangeStart);
            step_ = grid1_ = rules::GridAt(in.origin, in.vx, in.vy, in.px, in.py);
        }
    } else if (kind_ == Kind::SelDrag) grid1_ = rules::GridAt(in.origin, in.vx, in.vy, in.px, in.py);
}
void Touch::SelectRelease(World &w) {
    if (kind_ == Kind::SelPendOut) { // 範囲の外のタップ: そのマスだけを選ぶ（物なら名前も）
        selected_ = true;
        selection_ = {sel_start_.x, sel_start_.y, sel_start_.x, sel_start_.y};
        w.Sound(sound::SelectOn);
        w.ShowName(sel_start_.x, sel_start_.y);
    } else if (kind_ == Kind::SelDrag) { // 2 本の格子線の四角に丸ごと入るマス。幅か高さが 0 なら何も選ばない
        rules::Rect r;
        if (!rules::RectFromGrid(grid0_, grid1_, r)) { selected_ = false; return; }
        selected_ = true;
        selection_ = r;
        w.Sound(sound::SelectOn);
    }
}

void Touch::Sample(const Input &in, World &w) {
    if (!in.down) {
        if (down_ && in.mode == Mode::Select) SelectRelease(w);
        if (down_ && kind_ == Kind::Pick) { // 離したマスでスポイト
            if (finger_valid_) w.Pick(finger_.x, finger_.y);
            w.HideName();
        }
        Release();
        return;
    }
    if (!down_) { // 押し始め
        down_ = true;
        start_x_ = last_px_ = in.px;
        start_y_ = last_py_ = in.py;
        hold_frames_ = 0;
        w.BeginStroke();
        Cell t;
        const bool inside = rules::TouchTile(in.origin, in.vx, in.vy, in.px, in.py, t);
        last_ = inside ? t : Cell{-1, -1};
        finger_ = last_; finger_valid_ = inside;
        if (in.mode == Mode::Select) SelectPress(in, inside, t, w);
        else if (in.mode == Mode::Pick) {
            kind_ = Kind::Pick;
            if (inside) w.ShowNameAtPoint(t.x, t.y, in.px, in.py); else w.HideName();
        } else if (!inside) {
            w.HideName();
            kind_ = Kind::Ignore;
        } else if (in.mode == Mode::Erase) {
            w.HideName();
            kind_ = Kind::Erase;
            w.Erase(t.x, t.y);
        } else {
            std::uint32_t value;
            if (w.Item(t.x, t.y, value) && !rules::IsEmpty(value)) { // 物のマス: 名前を指に付け、長押しでスポイト
                w.ShowNameAtPoint(t.x, t.y, in.px, in.py);
                kind_ = Kind::Hold;
                hold_ = t;
                pick_x_ = in.px; pick_y_ = in.py;
            } else { // 空きのマス: なぞったマスに置く
                kind_ = Kind::Paint;
                w.Place(t.x, t.y);
                w.ShowNameAtPoint(t.x, t.y, in.px, in.py); // 置いた物の名前（置けなければ消える）
            }
        }
        return;
    }
    switch (kind_) {
    case Kind::Paint:
    case Kind::Erase:
        TraceTo(in, w);
        break;
    case Kind::Pick: { // 名前は指に付いていき、指の下のマスの名前になる
        Cell t;
        if (rules::TouchTile(in.origin, in.vx, in.vy, in.px, in.py, t)) w.ShowNameAtPoint(t.x, t.y, in.px, in.py);
        else w.HideName();
        break;
    }
    case Kind::Hold: {
        // 長押しのマスを出たら配置に切り替え、なぞった先に置く（長押しのマス自体は物があるので置かない）。
        Cell t;
        if (!rules::TouchTile(in.origin, in.vx, in.vy, in.px, in.py, t) || !(t == hold_)) {
            progress_ = -1.0f;
            kind_ = Kind::Paint;
            last_ = hold_;
            TraceTo(in, w);
            break;
        }
        const float dx = float(in.px - start_x_), dy = float(in.py - start_y_);
        if (dx * dx + dy * dy >= rules::HoldSlop * rules::HoldSlop) { kind_ = Kind::Ignore; progress_ = -1.0f; } // 長押しだけやめる
        break;
    }
    default:
        if (in.mode == Mode::Select) SelectMove(in, w);
        break;
    }
    last_px_ = in.px; last_py_ = in.py;
    Cell f;
    finger_valid_ = rules::TouchTile(in.origin, in.vx, in.vy, in.px, in.py, f);
    finger_ = finger_valid_ ? f : Cell{-1, -1};
    // 配置モードの名前は指に付いて動き、指の下のマスの名前にする。物が無ければ隠す。
    if (in.mode == Mode::Place) {
        if (finger_valid_) w.ShowNameAtPoint(f.x, f.y, in.px, in.py); else w.HideName();
    }
}

void Touch::Cancel(World &w) {
    if (!down_) return;
    if (kind_ == Kind::Pick || kind_ == Kind::Hold) w.HideName();
    Release();
    wait_up_ = true; // その指は離すまで使わない
}

void Touch::Step(const Input &in, World &w) {
    // 前のフレームでモード一覧へ渡した指の後始末（押したことを 1 フレーム以上渡してから離す）。
    if (list_held_) list_shown_down_ = true;
    if (list_up_next_) { list_held_ = false; list_up_next_ = false; }
    if (in.cancel || (in.busy && down_)) { // 指を取り上げられた: 確定せずに止める
        Cancel(w);
        if (list_stroke_) { list_stroke_ = false; list_held_ = false; list_up_next_ = false; }
        return;
    }
    if (wait_up_) { if (!in.down) wait_up_ = false; return; }
    if (list_stroke_) {
        if (in.down) { list_x_ = in.px; list_y_ = in.py; }
        else {
            list_stroke_ = false;
            if (list_shown_down_) list_held_ = false; else list_up_next_ = true;
        }
    } else if (in.down && !in.busy && !down_ && in.list) {
        list_stroke_ = list_held_ = true;
        list_shown_down_ = list_up_next_ = false;
        list_x_ = in.px; list_y_ = in.py;
    } else {
        Input sample = in;
        sample.down = in.down && !in.busy; // 出入りの途中は受け付けない
        Sample(sample, w);
    }
    // 範囲を引いている間、終点が格子線 1 本動くたびに音。
    if (in.mode == Mode::Select && kind_ == Kind::SelDrag && !(grid1_ == step_)) {
        step_ = grid1_;
        w.PitchedSound(sound::RangeStep, float(grid1_.x) * rules::WorldTile);
    }
    if (kind_ != Kind::Hold || !down_) return;
    ++hold_frames_;
    if (hold_frames_ >= rules::PickFrames) {
        std::uint32_t value;
        if (w.Item(hold_.x, hold_.y, value) && !rules::IsEmpty(value)) w.Pick(hold_.x, hold_.y);
        kind_ = Kind::Ignore;
        progress_ = -1.0f;
    } else if (hold_frames_ >= rules::PickShowFrames) {
        // バーは出た時点で空から伸び始める（全体は 15 フレームのまま）。
        progress_ = float(hold_frames_ - rules::PickShowFrames) / float(rules::PickFrames - rules::PickShowFrames);
    }
}

void Touch::Center(Mode mode, int vx, int vy, int side, bool pressed, bool held, World &w) {
    const bool shown = CenterShown();
    const auto r = rules::CenterRange(vx, vy, rules::RangeSide(side, mode));
    if (pressed && shown) {
        switch (mode) {
        case Mode::Place:
            w.BeginStroke();
            for (int y = r.y0; y <= r.y1; ++y) for (int x = r.x0; x <= r.x1; ++x) w.Place(x, y);
            break;
        case Mode::Erase:
            for (int y = r.y0; y <= r.y1; ++y) for (int x = r.x0; x <= r.x1; ++x) w.Erase(x, y);
            break;
        case Mode::Select: // タッチで範囲を引いて離した時と同じ
            w.HideName();
            selected_ = true;
            selection_ = r;
            w.Sound(sound::SelectOn);
            anchor_ = r;
            a_selecting_ = true;
            break;
        case Mode::Pick:
            w.Pick(r.x0, r.y0);
            break;
        default:
            break;
        }
    }
    if (!a_selecting_) return;
    if (!held || mode != Mode::Select || !shown || !selected_) { a_selecting_ = false; return; } // 離したら一覧（後の段）
    // 押した時の範囲と今の範囲を囲む四角へ広げる。広がるたびに「引く」の音。
    const auto e = rules::Bounding(anchor_, r);
    if (!(e == selection_)) {
        selection_ = e;
        w.PitchedSound(sound::RangeStep, float(r.x0) * rules::WorldTile);
    }
}
} // namespace gohan::features::map_editor
