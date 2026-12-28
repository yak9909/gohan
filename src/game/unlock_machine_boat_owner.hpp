#pragma once
#include "game/patch_set.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::save_unlock {
using Address = std::uintptr_t;
// 確認を開いた人と決定した人を照合する。画面を移った時も無効。
struct Owner {
    Address garden = 0, save = 0, actor = 0, scene = 0, net = 0;
    unsigned slot = 4;
    std::uint16_t playerId = 0, townId = 0;
    explicit operator bool() const { return garden && save && actor && scene && net && slot < 4 && playerId && townId; }
    bool operator==(const Owner &) const = default;
};
struct ByteEdit { Address address; std::uint8_t mask, value; };
// 対象全欄を先に検査し、全バイトを読んでから更新する。
// 値の変化を読戻し、異常時は同じ本人の同じ値だけ戻す。
template<std::size_t N, class Memory, class Current>
Result Apply(const Owner &confirmed, const std::array<ByteEdit, N> &edits, Memory &mem, Current current) {
    if (!confirmed || current() != confirmed) return Result::NotReady;
    std::array<std::uint8_t, N> old{}, wanted{};
    for (std::size_t i = 0; i < N; ++i) {
        const auto &edit = edits[i];
        if (!edit.mask || (edit.value & ~edit.mask) || !mem.Writable(edit.address) ||
            !mem.Read(edit.address, old[i])) return Result::NotReady;
        for (std::size_t j = 0; j < i; ++j) if (edits[j].address == edit.address) return Result::Failed;
        wanted[i] = (old[i] & ~edit.mask) | edit.value;
    }
    if (current() != confirmed) return Result::NotReady;
    std::size_t attempted = 0;
    bool ok = true;
    for (std::size_t i = 0; i < N; ++i) {
        attempted = i + 1;
        if (wanted[i] != old[i] && !mem.Write(edits[i].address, wanted[i])) { ok = false; break; }
    }
    // 書込み後に本人を再確認してから読戻す。古い領域は読まない。
    if (current() != confirmed) return Result::Failed;
    if (ok) {
        for (std::size_t i = 0; i < N; ++i) {
            std::uint8_t check = 0;
            if (!mem.Read(edits[i].address, check) || check != wanted[i]) { ok = false; break; }
        }
    }
    if (ok) return current() == confirmed ? Result::Ok : Result::Failed;
    // 他人に切り替わった場合は、古い領域を参照し直さない。
    if (current() == confirmed) {
        while (attempted) {
            const auto i = --attempted;
            std::uint8_t check = 0;
            if (old[i] != wanted[i] && mem.Writable(edits[i].address) &&
                mem.Read(edits[i].address, check) && check == wanted[i])
                mem.Write(edits[i].address, old[i]);
        }
    }
    return Result::Failed;
}
bool VerifyOwner();
Owner Current();
struct NativeMemory {
    bool Writable(Address address) const;
    bool Read(Address address, std::uint8_t &out) const;
    bool Write(Address address, std::uint8_t value) const;
};
} // namespace gohan::game::save_unlock
