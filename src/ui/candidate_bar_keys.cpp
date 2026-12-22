#include "ui/candidate_bar.hpp"

namespace gohan::ui::candidate_bar {
KeyBox KeyPlace(Key key) {
    switch (key) {
    case Key::SelectAll: return {279, 49, 39, 19};
    case Key::Left: return {279, 2, 19, 19};
    case Key::Right: return {299, 2, 19, 19};
    case Key::None: break;
    }
    return {};
}
Key KeyAt(int x, int y) {
    for (const auto key : {Key::SelectAll, Key::Left, Key::Right}) {
        const auto box = KeyPlace(key);
        if (x >= box.x && x < box.x + box.width && y >= box.y && y < box.y + box.height) return key;
    }
    return Key::None;
}
} // namespace gohan::ui::candidate_bar
