#pragma once
#include "game/choice_list.hpp"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gohan::ui::native_panels {
struct CatalogFake { bool used = false; bool InUse() const { return used; } };
struct ContentFake {
    int decision = -1;
    const char *failure = "";
    int TakeDecision() { const int n = decision; decision = -1; return n; }
    const char *Failure() const { return failure; }
};
struct ChoiceFake {
    bool used = false, leaving = false, waiting = false;
    unsigned shows = 0, closes = 0;
    int cancel = -1;
    std::vector<std::u16string> lines;
    ContentFake content;
    bool InUse() const { return used; }
    bool Waiting() const { return waiting; }
    std::uint32_t Generation() const { return shows; }
    ContentFake &Content() { return content; }
    bool Show(std::vector<std::u16string> rows, int index) {
        if (used) return false;
        used = true; leaving = waiting = false; content = {}; lines = std::move(rows); cancel = index; ++shows;
        return true;
    }
    void Close() { leaving = true; ++closes; }
    void Drain() { used = leaving = waiting = false; }
};
inline CatalogFake &Catalog() { static CatalogFake panel; return panel; }
inline ChoiceFake &Choices() { static ChoiceFake panel; return panel; }
}