#include "game/hhd_trash.hpp"
#include "game/heap.hpp"

namespace gohan::game {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
namespace {
constexpr std::size_t FileLimit = 0x10000;
constexpr unsigned CommandBytes = 0x2000;
constexpr std::uint32_t LayoutFree = 0x10000, LayoutContiguous = 0x2000; // Layout を組む前に要る空き
constexpr std::uint32_t ResourceSpare = 0x1000;                          // arc の写しのほかに残す空き
const char *const Motions[] = {"hhd_trash_in.bclan", "hhd_trash_out.bclan", "hhd_trash_on.bclan", "hhd_trash_off.bclan",
                               "hhd_trash_ok.bclan"};
} // namespace

SdFile &SharedTrashFile() {
    static SdFile file("hhd_decorate.arc", FileLimit);
    return file;
}

bool HhdTrash::HasRoom(const core::files::Buffer &file) {
    const auto bytes = std::uint32_t(file.size) + ResourceSpare;
    return heap::Measure(heap::Kind::Layout).Allows(LayoutFree, LayoutContiguous) &&
           heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, bytes);
}
bool HhdTrash::Build(const core::files::Buffer &file, std::uint8_t priority) {
    if (ready_) return true;
    if (!file || !arc_.Copy(file.data.get(), file.size) || !layout_.Build(arc_, "hhd_trash.bclyt", CommandBytes, priority))
        return false;
    for (unsigned i = 0; i < 5; ++i) if (!motions_[i].Load(arc_, Motions[i])) return false;
    // 縞の流れは出ている間ずっと回す。
    if (!loop_.Load(arc_, "hhd_trash_loop.bclan") || !loop_.Bind(layout_, "G_Loop")) return false;
    hit_ = layout_.Find("B_Base_00");
    position_ = layout_.Find("N_Pos_00");
    if (!hit_ || !position_) return false;
    ready_ = true;
    Play(Motion::In);
    return true;
}
void HhdTrash::Play(Motion motion) {
    if (!ready_) return;
    motions_[int(current_)].Unbind();
    current_ = motion;
    motions_[int(motion)].Bind(layout_, "G_InOut");
}
bool HhdTrash::Step() {
    if (!ready_) return false;
    loop_.Step();
    return motions_[int(current_)].Step();
}
bool HhdTrash::Center(float x, float y) {
    if (!ready_) return false;
    AcnlUiRectF005 rect;
    CALL(nwlyt_Pane_GetLocalRect)(&rect, hit_);
    return lyt::SetPosition(position_, x - hit_->translate[0] - (rect.left + rect.right) * 0.5f,
                            y - hit_->translate[1] - (rect.top + rect.bottom) * 0.5f);
}
void HhdTrash::Reset() {
    loop_.Reset();
    for (auto &m : motions_) m.Reset();
    layout_.Reset();
    arc_.Reset();
    hit_ = position_ = nullptr;
    current_ = Motion::In;
    ready_ = false;
}
#undef CALL
} // namespace gohan::game
