#include "util/slot.h"

#include <algorithm>

namespace aum::slot {

std::optional<int> findSlot(std::vector<Interval> occupied, int rangeLeft, int rangeRight, int width, int margin,
                            std::optional<int> stickTo) {
    if (width <= 0 || rangeRight - rangeLeft < width) {
        return std::nullopt;
    }
    // Clip to the range, drop empty spans, sort and merge.
    std::vector<Interval> v;
    for (auto iv : occupied) {
        iv.left = std::max(iv.left, rangeLeft);
        iv.right = std::min(iv.right, rangeRight);
        if (iv.right > iv.left) {
            v.push_back(iv);
        }
    }
    std::sort(v.begin(), v.end(), [](const Interval& a, const Interval& b) { return a.left < b.left; });
    std::vector<Interval> merged;
    for (const auto& iv : v) {
        if (!merged.empty() && iv.left <= merged.back().right) {
            merged.back().right = std::max(merged.back().right, iv.right);
        } else {
            merged.push_back(iv);
        }
    }
    // Free gaps, from right to left.
    std::vector<Interval> gaps;
    int cursor = rangeRight;
    for (auto it = merged.rbegin(); it != merged.rend(); ++it) {
        if (cursor > it->right) {
            gaps.push_back({it->right, cursor});
        }
        cursor = std::min(cursor, it->left);
    }
    if (cursor > rangeLeft) {
        gaps.push_back({rangeLeft, cursor});
    }
    // Gaps are ordered right to left, so the gap next to the tray wins when it is wide enough.
    // Always right-aligned: next to the app buttons / tray, as far as possible from what is on the left
    // (e.g. the weather text of the Widgets button, which UI Automation under-reports).
    for (const auto& g : gaps) {
        if (stickTo && (*stickTo < g.left || *stickTo >= g.right)) {
            continue;
        }
        const bool touchesLeft = g.left == rangeLeft;
        int need = width + (touchesLeft ? 0 : margin) + margin; // no margin needed at the taskbar's left edge
        if (g.right - g.left >= need) {
            return g.right - margin - width;
        }
    }
    return std::nullopt;
}

} // namespace aum::slot
