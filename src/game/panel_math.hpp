#pragma once
#include <algorithm>
namespace gohan::game {
inline float HalfDrag(float start, float now) { return start + (now - start) * 0.5f; }
inline bool OwnedDrag(const void *scroll, const void *owned, unsigned active, unsigned blocked, unsigned mode) {
    return owned && scroll == owned && active != 0 && blocked != 1 && mode == 2;
}
inline float LabelWidth(float measured) { return std::max(98.0f * 1.3f, measured + 60.0f); }
// 箱の文字の幅の見積もり（半角 9px・全角 15px。文字ごとに数える。実機で合わせた値）。
inline float LabelTextWidth(const char16_t *text, unsigned length) {
    float width = 0;
    for (unsigned i = 0; i < length; ++i) width += text[i] < 0x100 ? 9.0f : 15.0f;
    return width;
}
inline float LabelNext(float left, float width) { return left + (width + 6.0f) * 0.72f; }
}
