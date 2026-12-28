#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <utility>

namespace gohan::ui::native_panels {
struct FakeChoiceList {
    int decision=-1;
    void Prepare(std::vector<std::u16string>, int) { decision=-1; }
    int TakeDecision() { return std::exchange(decision,-1); }
};
struct FakePanel {
    FakeChoiceList list;
    std::vector<std::u16string> rows;
    std::uint32_t generation=0;
    int cancel_row=-1;
    bool used=false, closing=false;
    bool Show(std::vector<std::u16string> next, int cancel) {
        if (used) return false;
        rows=std::move(next); cancel_row=cancel; ++generation; used=true; closing=false; return true;
    }
    std::uint32_t Generation() const { return generation; }
    bool InUse() const { return used; }
    bool Waiting() const { return false; }
    FakeChoiceList &Content() { return list; }
    void Close() { if (used) closing=true; }
    void FinishClose() { if (closing) { used=closing=false; list.decision=-1; rows.clear(); } }
};
inline FakePanel choices, catalog;
inline FakePanel &Choices() { return choices; }
inline FakePanel &Catalog() { return catalog; }
}
