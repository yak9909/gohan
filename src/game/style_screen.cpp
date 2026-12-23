#include "game/style_screen.hpp"
#include "game/heap.hpp"
#include "game/memory.hpp"
#include <cstdio>
#include <cstring>

namespace gohan::game::style {
namespace {
using namespace generated;
using namespace tables;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr std::size_t FileLimit = 0x80000;
constexpr std::uint8_t Priority = 0xFF;    // 下画面は最前面
constexpr std::uint8_t TopPriority = 0xFE; // 上画面は gohan のメニュー（0xFF）のすぐ奥。同じ値だと後から足すこちらが手前になり、開いているメニューを隠す
constexpr unsigned FadeFrames = 5;      // 地と上画面が濃くなるまで
struct PartSpec { const char *name; unsigned commands; const char *group; };
constexpr PartSpec Specs[] = {
    {"hhd_bg", 0x2000, "G_InOut"}, {"hhd_face", 0x10000, "G_InOut"}, {"hhd_eye", 0x10000, "G_In"},
    {"hhd_hair", 0x20000, "G_In"}, {"hhd_top", 0x4000, "G_InOut"},
};
constexpr std::uint32_t ResourceSpare = 0x10000, CommandBytes = 0x2000 + 0x10000 * 2 + 0x20000 + 0x4000;
constexpr std::uint32_t CommandSpare = 0x10000, CommandContiguous = 0x20000;
// 窓のペインの中: 枠の並び（8 B ずつ、+4 = 材質）と数。
constexpr unsigned WindowFrames = 0x160, WindowFrameCount = 0x168, FrameBytes = 8, FrameMaterial = 4, MaxFrames = 8;
constexpr std::uint8_t MatrixFlags = 0x30; // 行列を作り直さなくてよい印

template <class T> T &At(void *base, unsigned offset) { return *reinterpret_cast<T *>(static_cast<std::uint8_t *>(base) + offset); }
NwLytPicture *Picture(NwLytPane *pane) { return reinterpret_cast<NwLytPicture *>(pane); }
std::uint8_t *ColourBytes(NwLytMaterial *material) { return reinterpret_cast<std::uint8_t *>(material->colors); }
void Write(NwLytMaterial *material, const Paint &paint) {
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(material))) return;
    auto *bytes = ColourBytes(material); // 不透明度は触らない
    std::memcpy(bytes, &paint.dark, 3);
    std::memcpy(bytes + 4, &paint.light, 3);
    material->flags &= ~4u; // GPU へ送り直させる
}
void Write(NwLytPicture *picture, const Paint &paint) { if (picture) Write(picture->material, paint); }
void WriteWindow(NwLytPane *window, const Paint &paint) {
    const auto frames = At<std::uintptr_t>(window, WindowFrames);
    if (!memory::IsHeapPointer(frames)) return;
    const unsigned count = At<std::uint8_t>(window, WindowFrameCount);
    for (unsigned i = 0; i < count && i < MaxFrames; ++i)
        Write(*reinterpret_cast<NwLytMaterial **>(frames + FrameBytes * i + FrameMaterial), paint);
}
float ReadPose(const NwLytPane *pane, Track::Target target) {
    switch (target) {
    case Track::Y: return pane->translate[1];
    case Track::Turn: return pane->rotate[2];
    case Track::ScaleX: return pane->scale[0];
    case Track::ScaleY: return pane->scale[1];
    case Track::Shown: break;
    }
    return pane->flags & 1u ? 1.0f : 0.0f;
}
void WritePose(NwLytPane *pane, Track::Target target, float value) {
    switch (target) {
    case Track::Y: pane->translate[1] = value; break;
    case Track::Turn: pane->rotate[2] = value; break;
    case Track::ScaleX: pane->scale[0] = value; break;
    case Track::ScaleY: pane->scale[1] = value; break;
    case Track::Shown: lyt::SetVisible(pane, value >= 0.5f); return;
    }
    pane->flags &= std::uint8_t(~MatrixFlags);
}
// 頂点の色の 1 要素。絵と文字で置き場所が違うので、ペイン自身の関数に任せる。
std::uint8_t ReadVertex(NwLytPane *pane, unsigned index) {
    return reinterpret_cast<std::uint8_t (*)(NwLytPane *, unsigned)>(pane->vptr->unk_14)(pane, index);
}
void WriteVertex(NwLytPane *pane, unsigned index, std::uint8_t value) {
    reinterpret_cast<void (*)(NwLytPane *, unsigned, std::uint8_t)>(pane->vptr->unk_18)(pane, index, value);
}
} // namespace

Screen::Screen() : file_("hhd_charcreate.arc", FileLimit) {}
void Screen::Open() {
    failure_ = Failure::None;
    view_ = {};
    decided_ = {};
    file_.Request();
}
PanelBuild Screen::Build() {
    if (file_.GetState() == SdFile::State::Idle) file_.Request(); // 下画面を取られて、組み直す時
    file_.Poll();
    if (file_.GetState() == SdFile::State::Loading) return PanelBuild::Pending;
    if (file_.GetState() != SdFile::State::Ready) {
        failure_ = Failure::File;
        return PanelBuild::Failed;
    }
    const auto bytes = std::uint32_t(file_.Data().size) + ResourceSpare;
    if (!heap::LayoutReserveLeft() || !heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, bytes) ||
        !heap::Measure(heap::Kind::Command, 0x80).Allows(CommandBytes + CommandSpare, CommandContiguous))
        failure_ = Failure::Memory;
    else if (!arc_.Copy(file_.Data().data.get(), file_.Data().size)) failure_ = Failure::File;
    else if (!BuildParts() || !FindPanes()) {
        if (failure_ == Failure::None) failure_ = Failure::Layout;
    }
    file_.Drop(); // ゲームのヒープへ写したので、プラグインの控えは返す
    if (failure_ != Failure::None) return PanelBuild::Failed;
    applied_valid_ = false;
    phase_ = Phase::None;
    return PanelBuild::Ready;
}
bool Screen::BuildParts() {
    for (unsigned i = 0; i < Layers; ++i) {
        const auto &spec = Specs[i];
        auto &part = parts_[i];
        char name[32];
        const auto load = [&](lyt::GroupAnim &anim, const char *kind) {
            std::snprintf(name, sizeof(name), "%s_%s.bclan", spec.name, kind);
            return anim.Load(arc_, name);
        };
        std::snprintf(name, sizeof(name), "%s.bclyt", spec.name);
        if (!part.layout.Build(arc_, name, spec.commands, i == Top ? TopPriority : Priority) || !load(part.in, "in") || !load(part.out, "out") ||
            !load(part.loop, "loop") || !part.loop.Bind(part.layout, "G_Loop"))
            return false;
        if (!heap::LayoutReserveLeft()) { // 1 枚ごとに測る。組めても、ゲームの使う空きを食い切る画面は出さない
            failure_ = Failure::Memory;
            return false;
        }
    }
    return true;
}
NwLytPane *Screen::Find(Layer layer, const char *format, int a, int b) {
    char name[24];
    std::snprintf(name, sizeof(name), format, a, b);
    return parts_[layer].layout.Find(name);
}
bool Screen::FindPanes() {
    panes_ = {};
    bool ok = true;
    const auto pane = [&](NwLytPane *&out, NwLytPane *found) { out = found; ok = ok && found; };
    const auto picture = [&](NwLytPicture *&out, NwLytPane *found) { out = Picture(found); ok = ok && found; };
    for (int i = 0; i < int(EyeShapes); ++i) {
        pane(panes_.eye_frame[i], Find(Eye, "e%02d_W_Frame", i));
        picture(panes_.eye[i], Find(Eye, "e%02d_P_Eye", i));
        picture(panes_.iris[i], Find(Eye, "e%02d_P_Iris", i));
        picture(panes_.eye_skin[i], Find(Eye, "e%02d_P_Base", i));
    }
    for (int frame = 0; frame < 3; ++frame) {
        pane(panes_.hair_page[frame], Find(Hair, "pg%d", frame));
        for (int i = 0; i < int(HairCells); ++i) {
            pane(panes_.hair_frame[frame][i], Find(Hair, "h%d%d_W_Frame", frame, i));
            picture(panes_.hair[frame][i], Find(Hair, "h%d%d_P_Hair", frame, i));
            picture(panes_.hair_skin[frame][i], Find(Hair, "h%d%d_P_Skin", frame, i));
        }
    }
    for (int i = 0; i < int(EyeColors); ++i) picture(panes_.eye_swatch[i], Find(Face, "ec%02d_P_Frame", i));
    for (int i = 0; i < int(Skins); ++i) picture(panes_.skin_swatch[i], Find(Face, "sc%02d_P_Frame", i));
    for (int i = 0; i < int(HairColors); ++i) picture(panes_.hair_swatch[i], Find(Face, "hc%02d_P_Frame", i));
    pane(panes_.hair_all, parts_[Hair].layout.Find("N_All"));
    pane(panes_.back_all, parts_[Back].layout.Find("N_All"));
    pane(panes_.top_all, parts_[Top].layout.Find("N_All"));
    pane(panes_.face_group, parts_[Face].layout.Find("N_EyeColor_00"));
    pane(panes_.hair_group, parts_[Face].layout.Find("N_HairSkinCol"));
    pane(panes_.mode_text, parts_[Face].layout.Find("b0_T_Btn"));
    pane(panes_.boy_icon, parts_[Face].layout.Find("P_HairIconB_00"));
    pane(panes_.girl_icon, parts_[Face].layout.Find("P_HairIconG_00"));
    return ok;
}

void Screen::Show(bool shown) {
    const Layer middle = applied_.hair_mode ? Hair : Eye; // 今描いている方
    if (shown && phase_ == Phase::None) {
        // 地の出る動きは 1 コマしか無いので使わず、地と上画面を少しずつ濃くする。
        for (const Layer layer : {Face, Eye, Top}) parts_[layer].in.Bind(parts_[layer].layout, Specs[layer].group);
        fade_ = 0;
        panes_.back_all->alpha = panes_.top_all->alpha = 0;
        phase_ = Phase::Entering;
    } else if (!shown && (phase_ == Phase::Entering || phase_ == Phase::Live)) {
        for (const Layer layer : {Back, Face, middle, Top}) {
            parts_[layer].in.Unbind();
            parts_[layer].out.Bind(parts_[layer].layout, Specs[layer].group);
        }
        phase_ = Phase::Leaving;
    } else if (!shown && phase_ == Phase::None) phase_ = Phase::Gone; // 出る前に閉じた
}
void Screen::Update() {
    bool moving = false;
    for (auto &part : parts_) {
        part.loop.Step();
        for (auto *anim : {&part.in, &part.out}) {
            if (!anim->Bound()) continue;
            if (anim->Step()) moving = true;
            else if (anim == &part.in) anim->Unbind(); // 値は残る。結んだままだと、押した形を上書きする
        }
    }
    if (phase_ == Phase::Entering && fade_ < FadeFrames) {
        ++fade_;
        panes_.back_all->alpha = panes_.top_all->alpha = std::uint8_t(255 * fade_ / FadeFrames);
        moving = true;
    }
    if (!moving) {
        if (phase_ == Phase::Entering) phase_ = Phase::Live;
        else if (phase_ == Phase::Leaving) {
            phase_ = Phase::Gone;
            return;
        }
    }
    Apply();
    StepPress();
}
void Screen::Draw() {
    for (const Layer layer : {Back, Face, applied_.hair_mode ? Hair : Eye}) parts_[layer].layout.Commit(1);
    parts_[Top].layout.Commit(0);
}
void Screen::Detach() {
    for (auto &part : parts_) part.layout.Detach();
}
void Screen::Reset() {
    pressing_ = {};
    for (auto &part : parts_) {
        part.in.Reset();
        part.out.Reset();
        part.loop.Reset();
        part.layout.Reset();
    }
    arc_.Reset();
    file_.Drop();
    panes_ = {};
    applied_ = {};
    applied_valid_ = false;
    phase_ = Phase::None;
}

// ---- 選んでいる物を部品へ写す。前と違う所だけ書く ----
void Screen::ApplyHairPages() {
    for (int frame = 0; frame < 3; ++frame) {
        const int page = view_.page + frame - 1;
        const bool shown = page >= 0 && page < HairPages;
        lyt::SetVisible(panes_.hair_page[frame], shown);
        for (int i = 0; shown && i < int(HairCells); ++i) {
            const int hair = page * int(HairCells) + i;
            char name[32];
            std::snprintf(name, sizeof(name), "sh_fce_%cHair_%02d.bclim", hair < 16 ? 'B' : 'G', hair % 16);
            lyt::SetTexture(panes_.hair[frame][i], arc_, name);
        }
    }
}
void Screen::Apply() {
    const View &want = view_, &was = applied_;
    const bool all = !applied_valid_;
    const auto changed = [&](auto View::*field) { return all || want.*field != was.*field; };
    const auto picked = [&](int Choice::*field) { return all || want.choice.*field != was.choice.*field; };
    // 色見本の枠は、選んだ物だけ出す。外れた枠の色も戻す（触れた時にも出るため）。
    const auto swatches = [](auto &frames, int selected) {
        int i = 0;
        for (auto *frame : frames) {
            lyt::SetVisible(&frame->pane, i == selected);
            Write(frame, i == selected ? SwatchSelected : Normal);
            ++i;
        }
    };
    lyt::SetPosition(panes_.hair_all, want.offset, panes_.hair_all->translate[1]);
    if (changed(&View::girl)) {
        char name[32];
        for (int i = 0; i < int(EyeShapes); ++i) {
            std::snprintf(name, sizeof(name), "sh_fce_%cEye_%02d.bclim", want.girl ? 'G' : 'B', i);
            lyt::SetTexture(panes_.eye[i], arc_, name);
            std::snprintf(name, sizeof(name), "sh_fce_%cEyeB_%02d.bclim", want.girl ? 'G' : 'B', i);
            lyt::SetTexture(panes_.iris[i], arc_, name);
        }
        lyt::SetVisible(panes_.boy_icon, !want.girl);
        lyt::SetVisible(panes_.girl_icon, want.girl);
    }
    if (changed(&View::page)) ApplyHairPages();
    if (changed(&View::hair_mode)) {
        lyt::SetVisible(panes_.face_group, !want.hair_mode);
        lyt::SetVisible(panes_.hair_group, want.hair_mode);
        const std::u16string_view text = want.hair_mode ? u"かお" : u"かみがた"; // 押すと移る先
        CALL(nwlyt_TextBox_SetString)(reinterpret_cast<NwLytTextBox *>(panes_.mode_text), reinterpret_cast<const std::uint16_t *>(text.data()), 0,
                                      unsigned(text.size()));
    }
    if (picked(&Choice::eye_shape))
        for (int i = 0; i < int(EyeShapes); ++i) WriteWindow(panes_.eye_frame[i], i == want.choice.eye_shape ? EyeSelected : Normal);
    if (picked(&Choice::hair) || changed(&View::page))
        for (int frame = 0; frame < 3; ++frame)
            for (int i = 0; i < int(HairCells); ++i)
                WriteWindow(panes_.hair_frame[frame][i],
                            (want.page + frame - 1) * int(HairCells) + i == want.choice.hair ? HairSelected : Normal);
    if (picked(&Choice::eye_color)) {
        swatches(panes_.eye_swatch, want.choice.eye_color);
        if (const int c = want.choice.eye_color; c >= 0)
            for (auto *iris : panes_.iris) Write(iris, {EyeColor[c], EyeColor[c]});
    }
    if (picked(&Choice::skin)) {
        swatches(panes_.skin_swatch, want.choice.skin);
        if (const int c = want.choice.skin; c >= 0) {
            for (auto *skin : panes_.eye_skin) Write(skin, {{0, 0, 0}, Skin[c].light});
            for (auto &frame : panes_.hair_skin) for (auto *skin : frame) Write(skin, Skin[c]);
        }
    }
    if (picked(&Choice::hair_color)) {
        swatches(panes_.hair_swatch, want.choice.hair_color);
        if (const int c = want.choice.hair_color; c >= 0)
            for (auto &frame : panes_.hair) for (auto *hair : frame) Write(hair, HairColor[c]);
    }
    applied_ = want;
    applied_valid_ = true;
}

// ---- 押した時の動き ----
// 下のボタンの色の行と、その対象のペイン。f(行の番号, 2 つ目か, 行, ペイン)。
static_assert(std::size(ModeColors) <= 40 && std::size(DecideColors) <= 40); // Pressing::colour の行数
template <class F> void Screen::EachColour(F f) {
    const auto visit = [&](const auto &rows) {
        unsigned n = 0;
        for (const auto &row : rows) {
            constexpr const char *Names[] = {"%s_P_Btn", "%s_P_BtnFre", "%s_T_Btn"};
            for (unsigned second = 0; second < (row.pane == ColorRow::Text ? 2u : 1u); ++second) {
                char name[24];
                std::snprintf(name, sizeof(name), second ? "%s_TW_Btn" : Names[row.pane], pressing_.prefix);
                if (auto *pane = parts_[Face].layout.Find(name); pane && (!row.material || Picture(pane)->material)) f(n, second, row, pane);
            }
            ++n;
        }
    };
    if (pressing_.target.kind == Target::Mode) visit(ModeColors);
    else if (pressing_.target.kind == Target::Decide) visit(DecideColors);
}
void Screen::BeginPress(Target target) {
    pressing_ = {};
    auto &p = pressing_;
    const auto set = [&](const Press &press, Layer layer, const char *format, int a, int b = 0) {
        p.press = &press;
        p.layer = layer;
        std::snprintf(p.prefix, sizeof(p.prefix), format, a, b);
    };
    switch (target.kind) {
    case Target::EyeShape: set(CellPress, Eye, "e%02d", target.index); break;
    case Target::EyeColor: set(SwatchPress, Face, "ec%02d", target.index); break;
    case Target::Skin: set(SwatchPress, Face, "sc%02d", target.index); break;
    case Target::HairColor: set(SwatchPress, Face, "hc%02d", target.index); break;
    case Target::Hair:
        if (const int frame = target.index / int(HairCells) - view_.page + 1; frame >= 0 && frame < 3)
            set(CellPress, Hair, "h%d%d", frame, target.index % int(HairCells));
        break;
    case Target::Mode: set(ButtonPress, Face, "b%d", 0); break;
    case Target::Decide: set(ButtonPress, Face, "b%d", 1); break;
    default: break;
    }
    if (!p.press) return;
    p.target = target;
    for (unsigned i = 0; i < p.press->count; ++i) {
        const auto &track = p.press->tracks[i];
        char name[24];
        std::snprintf(name, sizeof(name), "%s_%s", p.prefix, track.pane);
        if (auto *pane = parts_[p.layer].layout.Find(name)) p.pose[i] = {pane, track.target, ReadPose(pane, track.target)};
    }
    EachColour([&](unsigned n, unsigned second, const ColorRow &row, NwLytPane *pane) {
        p.colour[n][second] = row.material ? ColourBytes(Picture(pane)->material)[row.index] : ReadVertex(pane, row.index);
    });
}
void Screen::Pose(bool deciding, float frame) {
    const unsigned colour = deciding ? unsigned(frame) : 0;
    EachColour([&](unsigned, unsigned, const ColorRow &row, NwLytPane *pane) {
        const auto value = row.value[colour < 9 ? colour : 8];
        if (!row.material) return WriteVertex(pane, row.index, value);
        ColourBytes(Picture(pane)->material)[row.index] = value;
        Picture(pane)->material->flags &= ~4u;
    });
    for (unsigned i = 0; i < pressing_.press->count; ++i) {
        const auto &track = pressing_.press->tracks[i];
        if (pressing_.pose[i].pane)
            WritePose(pressing_.pose[i].pane, track.target, deciding ? Evaluate(track.decide, track.count, frame) : track.touched);
    }
}
// 形を元へ戻す。決めた後（動きの途中で打ち切る時も）は、色見本の枠は選んだ物に合わせて塗り直す。最後まで動いたら、ボタンの色は最後のコマのまま残す。
void Screen::EndPress(bool decided) {
    auto &p = pressing_;
    for (const auto &pose : p.pose) {
        if (!pose.pane) continue;
        if ((decided || p.deciding) && pose.target == Track::Shown) applied_valid_ = false;
        else WritePose(pose.pane, pose.target, pose.base);
    }
    if (!decided)
        EachColour([&](unsigned n, unsigned second, const ColorRow &row, NwLytPane *pane) {
            if (!row.material) return WriteVertex(pane, row.index, p.colour[n][second]);
            ColourBytes(Picture(pane)->material)[row.index] = p.colour[n][second];
            Picture(pane)->material->flags &= ~4u;
        });
    p = {};
}
void Screen::StepPress() {
    auto &p = pressing_;
    if (decided_.kind) {
        if (p.target != decided_) {
            if (p.press) EndPress(false);
            BeginPress(decided_);
        }
        p.deciding = p.press != nullptr;
        p.frame = 0;
        decided_ = {};
    }
    if (p.deciding) {
        Pose(true, p.frame);
        if (++p.frame > p.press->frames) EndPress(true);
        return;
    }
    if (p.target != view_.pressed) {
        if (p.press) EndPress(false);
        if (view_.pressed.kind) BeginPress(view_.pressed);
    }
    if (p.press) Pose(false, 0);
}
#undef CALL
} // namespace gohan::game::style
