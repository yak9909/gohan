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

// 選択を解く（空きのマスだけの範囲も選択なので、範囲があれば鳴らす）。
void Touch::CancelSelection(World &w) {
    if (selected_) w.Sound(sound::SelectOff);
    ClearSelection();
}
bool Touch::ShownSelection(rules::Rect &r) const {
    if (kind_ == Kind::SelDrag) return rules::RectFromGrid(grid0_, grid1_, r);
    r = selection_;
    return selected_;
}
Touch::Look Touch::ItemLook(int x, int y) const {
    if (!Selected(x, y)) return Look::Plain;
    return drop_frames_ <= rules::PulseEnd ? Look::Dropped : Look::Selected;
}
// 枠: 引いている間は吸着した 2 点と印。離した後は選んだ四角（運んでいる間は行き先のずれだけ動く）。
bool Touch::Frame(int vx, int vy, Cell &a, Cell &b, bool &markers) const {
    if (kind_ == Kind::SelDrag) { a = grid0_; b = grid1_; markers = true; return true; }
    if (!selected_) return false;
    int ox = 0, oy = 0;
    if (carry_ != Carry::None) CarryOffset(vx, vy, ox, oy);
    a = {selection_.x0 + ox, selection_.y0 + oy};
    b = {selection_.x1 + 1 + ox, selection_.y1 + 1 + oy};
    markers = false;
    return true;
}

// ---- 運ぶ ----
// 選択の中の空きでないマスの値（旗ごと）を写す。
unsigned Touch::Capture(World &w) {
    carried_.clear();
    for (int y = selection_.y0; y <= selection_.y1; ++y)
        for (int x = selection_.x0; x <= selection_.x1; ++x) {
            std::uint32_t value;
            if (!Selected(x, y) || !w.Item(x, y, value) || rules::IsEmpty(value) || carried_.size() >= rules::MaxCarry) continue;
            carried_.push_back({std::int16_t(x), std::int16_t(y), value});
        }
    return unsigned(carried_.size());
}
void Touch::StartCarry(Carry mode, int vx, int vy, int px, int py, World &w) {
    carry_ = mode;
    carry_vx_ = vx; carry_vy_ = vy;
    press_x_ = px; press_y_ = py;
    base_x_ = base_y_ = pix_x_ = pix_y_ = 0.0f;
    snap_x_ = snap_y_ = sound_x_ = sound_y_ = 0;
    carry_frames_ = 0;
    drop_frames_ = ~0u;
    w.Sound(sound::PickUp);
}
// 持ち上げる。基準 = 今の指の位置と今の盤面。
bool Touch::Lift(Carry mode, int vx, int vy, int px, int py, World &w) {
    if (!Capture(w)) return false;
    w.HideName();
    StartCarry(mode, vx, vy, px, py, w);
    return true;
}
void Touch::MoveCarry(int px, int py) {
    pix_x_ = base_x_ + float(px) - float(press_x_);
    pix_y_ = base_y_ + float(py) - float(press_y_);
    snap_x_ = rules::SnapAxis(pix_x_, snap_x_);
    snap_y_ = rules::SnapAxis(pix_y_, snap_y_);
}
// 置けるか: 行き先が全部村の中（物があれば上書きするので、ほかに置けない場所は無い）。
bool Touch::Placeable(int ox, int oy, World &w) const {
    for (const auto &c : carried_) {
        std::uint32_t value;
        if (!w.Item(c.x + ox, c.y + oy, value)) return false;
    }
    return true;
}
// 移動の音の音程（先頭の物の行き先の中心の世界 x）。
float Touch::CarryWorldX(int ox) const {
    return carried_.empty() ? 0.0f : (float(carried_[0].x + ox) + 0.5f) * rules::WorldTile;
}
void Touch::Commit(int vx, int vy, World &w) {
    int ox, oy;
    CarryOffset(vx, vy, ox, oy);
    const bool move = Moving();
    carry_ = Carry::None;
    if (!Placeable(ox, oy, w)) { w.Sound(sound::Invalid); return; } // 置けないので元へ戻す
    w.Sound(sound::Put);
    drop_frames_ = 0;
    if (!ox && !oy) return; // 元の場所（移動なら何もしない・複製なら同じ物を上書きするだけ）
    if (move) for (const auto &c : carried_) w.Erase(c.x, c.y);
    for (const auto &c : carried_) {
        const int x = c.x + ox, y = c.y + oy;
        std::uint32_t value;
        if (!w.Item(x, y, value)) continue;
        if (!rules::IsEmpty(value)) w.Erase(x, y); // 上書き
        w.Put(x, y, c.value);
    }
    // 範囲も行き先へ。選択 = 行き先の四角のうち空きのマス ＋ 運んだ物が着いたマス（元からあって運んでいない物は選ばない）。
    selection_.x0 += ox; selection_.x1 += ox;
    selection_.y0 += oy; selection_.y1 += oy;
    if (!mask_) mask_ = std::make_unique<rules::SelectionMask>();
    mask_->Clear();
    for (int y = selection_.y0; y <= selection_.y1; ++y)
        for (int x = selection_.x0; x <= selection_.x1; ++x) {
            std::uint32_t value;
            if (w.Item(x, y, value) && rules::IsEmpty(value)) mask_->Set(x, y);
        }
    for (const auto &c : carried_) mask_->Set(c.x + ox, c.y + oy);
    masked_ = true;
}
void Touch::CancelCarry() {
    carry_ = Carry::None;
    carried_.clear();
}

// ---- 範囲選択のタッチ ----
void Touch::SelectPress(const Input &in, bool inside, Cell t, World &w) {
    if (carry_ == Carry::CopyArmed || carry_ == Carry::MoveArmed) {
        if (inside) { // 次のタッチで写し（移動なら元の物）を動かす。今までの動きを基準に足す
            carry_ = carry_ == Carry::CopyArmed ? Carry::Copy : Carry::Move;
            press_x_ = in.px; press_y_ = in.py;
            base_x_ = pix_x_; base_y_ = pix_y_;
            kind_ = Kind::CarryDrag;
        } else {
            CancelCarry();
            w.Sound(sound::Invalid);
            kind_ = Kind::Ignore;
        }
        return;
    }
    if (!inside) { // 盤面の外: 名前を隠して選択を解く
        w.HideName();
        CancelSelection(w);
        kind_ = Kind::Ignore;
        return;
    }
    sel_start_ = t;
    if (Selected(t.x, t.y)) { kind_ = Kind::SelPendIn; return; } // 範囲の中: 離せば一覧、長押し・動かすと持ち上げ
    CancelSelection(w); // 範囲の外を押した = 前の選択を解く
    grid0_ = grid1_ = rules::GridAt(in.origin, in.vx, in.vy, in.px, in.py);
    kind_ = Kind::SelPendOut;
}
void Touch::SelectMove(const Input &in, World &w) {
    switch (kind_) {
    case Kind::SelPendIn: { // 24 画素動いたら持ち上げる（基準は押した点）
        const float dx = float(in.px - start_x_), dy = float(in.py - start_y_);
        if (dx * dx + dy * dy >= rules::HoldSlop * rules::HoldSlop) {
            if (Lift(Carry::Move, in.vx, in.vy, start_x_, start_y_, w)) { kind_ = Kind::CarryDrag; MoveCarry(in.px, in.py); }
            else kind_ = Kind::Ignore;
        }
        break;
    }
    case Kind::SelPendOut: {
        Cell t;
        if (!rules::TouchTile(in.origin, in.vx, in.vy, in.px, in.py, t) || !(t == sel_start_)) {
            w.HideName(); // マスを出たら範囲を引く
            kind_ = Kind::SelDrag;
            w.Sound(sound::RangeStart);
            step_ = grid1_ = rules::GridAt(in.origin, in.vx, in.vy, in.px, in.py);
        }
        break;
    }
    case Kind::SelDrag: grid1_ = rules::GridAt(in.origin, in.vx, in.vy, in.px, in.py); break;
    case Kind::CarryDrag: MoveCarry(in.px, in.py); break;
    default: break;
    }
}
void Touch::SelectRelease(const Input &in, World &w) {
    switch (kind_) {
    case Kind::SelPendIn: // 範囲の中のタップ: 押したマスを基準に一覧
        w.OpenList(sel_start_.x, sel_start_.y);
        list_busy_ = w.ListBusy();
        break;
    case Kind::SelPendOut: // 範囲の外のタップ: そのマスだけを選ぶ（物なら名前も）
        selected_ = true; masked_ = false;
        selection_ = {sel_start_.x, sel_start_.y, sel_start_.x, sel_start_.y};
        drop_frames_ = ~0u;
        w.Sound(sound::SelectOn);
        w.ShowName(sel_start_.x, sel_start_.y);
        break;
    case Kind::SelDrag: { // 2 本の格子線の四角に丸ごと入るマス。幅か高さが 0 なら何も選ばない
        rules::Rect r;
        if (!rules::RectFromGrid(grid0_, grid1_, r)) { ClearSelection(); break; }
        selected_ = true; masked_ = false;
        selection_ = r;
        drop_frames_ = ~0u;
        w.Sound(sound::SelectOn);
        break;
    }
    case Kind::CarryDrag: Commit(in.vx, in.vy, w); break;
    default: break;
    }
}
// 毎フレーム（範囲選択の間）: 範囲の中の長押しで持ち上げる・引いている間の音・行き先が変わった音・置いた直後の拍。
void Touch::SelectFrame(const Input &in, World &w) {
    if (kind_ == Kind::SelPendIn && down_ && ++hold_frames_ >= rules::LiftFrames)
        kind_ = Lift(Carry::Move, in.vx, in.vy, last_px_, last_py_, w) ? Kind::CarryDrag : Kind::Ignore;
    if (kind_ == Kind::SelDrag && !(grid1_ == step_)) { // 終点が格子線 1 本動いた
        step_ = grid1_;
        w.PitchedSound(sound::RangeStep, float(grid1_.x) * rules::WorldTile);
    }
    if (carry_ != Carry::None) {
        ++carry_frames_;
        int ox, oy;
        CarryOffset(in.vx, in.vy, ox, oy);
        if (ox != sound_x_ || oy != sound_y_) {
            sound_x_ = ox; sound_y_ = oy;
            if (Placeable(ox, oy, w)) w.PitchedSound(sound::CarryStep, CarryWorldX(ox));
            else w.Sound(sound::Invalid);
        }
    }
    if (drop_frames_ <= rules::PulseEnd) ++drop_frames_;
}

void Touch::Sample(const Input &in, World &w) {
    // 一覧が出ている間はゲームがタッチを使う。閉じた後も、その指を離すまでは使わない。
    if (wait_up_) {
        if (!in.down) wait_up_ = false;
        return;
    }
    if (list_busy_) {
        if (in.down) { Release(); wait_up_ = true; }
        return;
    }
    if (!in.down) {
        if (down_ && in.mode == Mode::Select) SelectRelease(in, w);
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

void Touch::Step(const Input &in, World &w) {
    list_busy_ = w.ListBusy();
    // 前のフレームでモード一覧へ渡した指の後始末（押したことを 1 フレーム以上渡してから離す）。
    if (list_held_) list_shown_down_ = true;
    if (list_up_next_) { list_held_ = false; list_up_next_ = false; }
    if (list_stroke_) {
        if (in.down) { list_x_ = in.px; list_y_ = in.py; }
        else {
            list_stroke_ = false;
            if (list_shown_down_) list_held_ = false; else list_up_next_ = true;
        }
    } else if (in.down && !in.busy && !down_ && !list_busy_ && !wait_up_ && in.list) { // 旧版との差: 範囲の一覧が使った指は離すまで渡さない（旧版は閉じ終わった時にモード一覧の押下になった）
        list_stroke_ = list_held_ = true;
        list_shown_down_ = list_up_next_ = false;
        list_x_ = in.px; list_y_ = in.py;
    } else {
        Input sample = in;
        sample.down = in.down && !in.busy; // 出入りの途中は受け付けない
        Sample(sample, w);
    }
    if (in.mode == Mode::Select) SelectFrame(in, w);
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
    list_busy_ = w.ListBusy();
    const bool shown = CenterShown();
    const auto r = rules::CenterRange(vx, vy, rules::RangeSide(side, mode));
    // 「複製」「移動」で浮かべて待っている間の A = 今の盤面の分だけずらして置く（スライドパッドで動かしてから A）。
    if (pressed && (carry_ == Carry::CopyArmed || carry_ == Carry::MoveArmed) && !down_ && !list_busy_) {
        Commit(vx, vy, w);
        return;
    }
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
            selected_ = true; masked_ = false;
            selection_ = r;
            drop_frames_ = ~0u;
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
    if (!held || mode != Mode::Select || !shown || !selected_) {
        // A を離した: 選んだ範囲の一覧を出す（タッチで範囲の中をタップした時と同じ一覧。基準は盤面の真ん中）。
        if (!held && mode == Mode::Select && shown && selected_) {
            w.OpenList(vx + View / 2, vy + View / 2);
            list_busy_ = w.ListBusy();
        }
        a_selecting_ = false;
        return;
    }
    // 押した時の範囲と今の範囲を囲む四角へ広げる。広がるたびに「引く」の音。
    const auto e = rules::Bounding(anchor_, r);
    if (!(e == selection_)) {
        selection_ = e;
        masked_ = false;
        w.PitchedSound(sound::RangeStep, float(r.x0) * rules::WorldTile);
    }
}

void Touch::LeaveSelect(World &w) {
    w.CloseList();
    CancelCarry();
    ClearSelection();
}

void Touch::RunListAction(int row, int vx, int vy, World &w) {
    switch (row) {
    case 0: // 複製: 写しが浮かび、次のタッチで動かして離した所に置く（A でも置ける）
        if (Capture(w)) StartCarry(Carry::CopyArmed, vx, vy, 0, 0, w);
        break;
    case 1: // 削除: 選択のマスを全部消す
        for (int y = selection_.y0; y <= selection_.y1; ++y)
            for (int x = selection_.x0; x <= selection_.x1; ++x) if (Selected(x, y)) w.Erase(x, y);
        break;
    case 2: // 埋める: 選択のマスの空きに配置するアイテムを置く
        w.BeginStroke();
        for (int y = selection_.y0; y <= selection_.y1; ++y)
            for (int x = selection_.x0; x <= selection_.x1; ++x) if (Selected(x, y)) w.Place(x, y);
        break;
    case 3: // 移動: 浮かべて、次のタッチで動かして離した所へ（元は消える）
        if (Capture(w)) StartCarry(Carry::MoveArmed, vx, vy, 0, 0, w);
        break;
    default: // やめる
        break;
    }
}
} // namespace gohan::features::map_editor
