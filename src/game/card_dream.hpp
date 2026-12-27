#pragma once
#include <array>
#include <cstdint>

namespace gohan::game::card::dream {
inline constexpr unsigned Kind = 10, DigitCount = 12;
inline constexpr std::uint64_t Maximum = 0xFFFFFFFFFFFFULL;
enum class PollResult { Pending, Finished, Failed };
using InputText = std::array<std::uint16_t, DigitCount + 1>;
struct SavedAddress {
    std::uint64_t raw = 0;
    std::uint8_t flags = 0, legacy = 0;
    bool operator==(const SavedAddress &) const = default;
};
// 純正の読み出しは生値の下位40bitと、別欄の上位8bitを合成する。
// 保存用QWORDへ16進入力をそのまま書くと、表示・再編集の値が異なる。
inline constexpr std::uint64_t RawMask = 0xFFFFFFFFFFULL;
constexpr bool Present(SavedAddress saved) { return (saved.flags & 1u) && saved.raw; }
constexpr std::uint64_t SavedValue(SavedAddress saved) {
    return (std::uint64_t(saved.legacy) << 40) | (saved.raw & RawMask);
}
// 既存の番号表現を使えるなら維持する。全0は純正の未設定判定と衝突する。
constexpr bool PrepareSave(SavedAddress before, std::uint64_t value, SavedAddress &out) {
    if (!value || value > Maximum) return false;
    if (Present(before) && SavedValue(before) == value) { out = before; return true; }
    // 下位40bitは番号、生値の上位の既存余剰ビットは残す必要がない。
    SavedAddress next{value & RawMask, static_cast<std::uint8_t>(before.flags | 1u),
                      static_cast<std::uint8_t>(value >> 40)};
    // 元の高位に余剰ビットがあっても読み出しが同じなら同値・同形式のまま。
    if ((before.raw & RawMask) == next.raw && before.raw) next.raw = before.raw;
    // 上位8bitだけの番号では有効判定の生値非0条件と両立させる。
    // 純正読み出しに影響しない40bit目を立て、実際のgetterでも照合する。
    if (!next.raw) next.raw = RawMask + 1;
    if (!Present(next) || SavedValue(next) != value) return false;
    out = next;
    return true;
}
constexpr bool DisplayCurrent(bool refreshed, SavedAddress rendered, SavedAddress current, unsigned oldPublic, unsigned nowPublic) {
    return refreshed && rendered == current && oldPublic == nowPublic;
}
struct InitialNumber { std::uint64_t value = 0; unsigned digits = 0; };
constexpr InitialNumber Initial(std::uint64_t number, bool valid) {
    return valid && number <= Maximum ? InitialNumber{number, DigitCount} : InitialNumber{};
}
constexpr InputText Encode(InitialNumber seed) {
    InputText text{};
    if (seed.digits != DigitCount || seed.value > Maximum) return text;
    for (unsigned i = 0; i < DigitCount; ++i) {
        const unsigned nibble = (seed.value >> (4 * (DigitCount - i - 1))) & 15u;
        text[i] = nibble < 10 ? '0' + nibble : 'A' + nibble - 10;
    }
    return text;
}
// ハイフンは純正UIの飾り。入力バッファは12文字の16進数だけ。
constexpr bool Decode(const InputText &text, std::uint64_t &number) {
    if (text[DigitCount]) return false;
    std::uint64_t sum = 0;
    for (unsigned i = 0; i < DigitCount; ++i) {
        const unsigned c = text[i];
        unsigned nibble = 0;
        if (c >= '0' && c <= '9') nibble = c - '0';
        else if (c >= 'A' && c <= 'F') nibble = c - 'A' + 10;
        else if (c >= 'a' && c <= 'f') nibble = c - 'a' + 10;
        else return false;
        sum = (sum << 4) | nibble;
    }
    number = sum;
    return true;
}
constexpr bool OwnNotification(bool context, bool noOtherInput, std::uint64_t shared, unsigned result,
                               std::uint64_t expected, unsigned expectedResult) {
    return context && noOtherInput && shared == expected && result == expectedResult;
}
constexpr bool MayNeutralize(bool sameActor, unsigned mode) { return sameActor && mode == Kind; }
class InputSession {
  public:
    bool Begin(std::uintptr_t owner, SavedAddress saved, InitialNumber initial) {
        if (Busy() || !owner) return false;
        owner_ = owner; saved_ = saved; initial_ = initial;
        return true;
    }
    bool Attach(std::uintptr_t child) {
        if (!Busy() || !child || (child_ && child != child_)) return false;
        child_ = child;
        return true;
    }
    bool End(std::uintptr_t child, unsigned result, std::uint64_t value, bool matched = true) {
        if (!Busy() || !child || child != child_ || finished_) return false;
        finished_ = true; valid_ = result == 0 || (result == 1 && matched && value && value <= Maximum);
        if (valid_ && result == 1 && !aborted_) { commit_ = true; number_ = value; }
        return true;
    }
    void Abort() { if (Busy()) { aborted_ = true; commit_ = false; } }
    bool Busy() const { return owner_ != 0; }
    bool Aborted() const { return aborted_; }
    bool Finished() const { return finished_; }
    bool Valid() const { return finished_ && valid_; }
    bool Commit(std::uintptr_t owner, const SavedAddress &saved, bool stopping = false) const {
        return !stopping && Valid() && commit_ && !aborted_ && owner == owner_ && saved == saved_;
    }
    std::uintptr_t Owner() const { return owner_; }
    std::uintptr_t Child() const { return child_; }
    std::uint64_t Number() const { return number_; }
    InitialNumber Seed() const { return initial_; }
    void Clear() { *this = {}; }
  private:
    std::uintptr_t owner_ = 0, child_ = 0;
    SavedAddress saved_;
    InitialNumber initial_;
    std::uint64_t number_ = 0;
    bool aborted_ = false, finished_ = false, valid_ = false, commit_ = false;
};
bool Wire();
void RequestShutdown();
void Shutdown();
bool CanBegin(std::uintptr_t localPlayer);
bool Begin(std::uintptr_t localPlayer);
PollResult Step();
void Abort();
bool Busy();
// フレーム上の本人カードだけ通常の描画関数を用いて更新・復元する。
void RefreshDisplay();
bool RestoreDisplay();
} // namespace gohan::game::card::dream
