#pragma once
#include "game/patch_set.hpp"
#include "game/switch_watch.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::save_unlock {
using Address = std::uintptr_t;
enum class Phase { Capture, Commit };
enum class Refusal { None, Unavailable, NotInTown, Moving, Saving, Online, Person, Menu };
// 部屋遷移を受理した印は稼働中も1。場面の初期化と、次の部屋や要求の有無を別に見る。
inline Refusal Area(const switch_watch::Sample &s, unsigned entering, unsigned fade) {
    if (s[switch_watch::Room] != 0) return Refusal::NotInTown;
    if (s[switch_watch::NextRoom] != 0xA5 || s[switch_watch::Requested] != 0xFFFF ||
        !s[switch_watch::Scene] || !s[switch_watch::Actor] || entering || fade ||
        s[switch_watch::FirstBackup] || s[switch_watch::FirstBackup + 1] ||
        s[switch_watch::FirstBackup + 2]) return Refusal::Moving;
    return Refusal::None;
}
inline bool NetOffline(unsigned mode, unsigned own, unsigned peers, unsigned flag, unsigned count) {
    peers &= 0xF;
    return mode == 6 && !flag && count <= 1 &&
        (!peers || (own < 4 && (peers & ~(1u << own)) == 0));
}
// 読取・本人捕捉では純正一覧が開いていてもよい。確定だけ完全退場後に行う。
inline Refusal Activity(Phase phase, bool saving, bool offline, bool menuIdle) {
    if (saving) return Refusal::Saving;
    if (!offline) return Refusal::Online;
    if (phase == Phase::Commit && !menuIdle) return Refusal::Menu;
    return Refusal::None;
}
inline const char *ReasonText(Refusal reason) {
    switch (reason) {
    case Refusal::NotInTown: return "自分の村の屋外で使ってください";
    case Refusal::Moving: return "村の移動・準備が終わってから使ってください";
    case Refusal::Saving: return "セーブが終わってから使ってください";
    case Refusal::Online: return "通信を終えてから使ってください";
    case Refusal::Person: return "本人か村の状態が変わったため中止しました";
    case Refusal::Menu: return "ほかの画面を閉じてから使ってください";
    default: return "村の状態を確認できませんでした";
    }
}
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
Owner Current(Phase phase = Phase::Capture, Refusal *why = nullptr);
struct NativeMemory {
    bool Writable(Address address) const;
    bool Read(Address address, std::uint8_t &out) const;
    bool Write(Address address, std::uint8_t value) const;
};
} // namespace gohan::game::save_unlock
