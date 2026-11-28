#pragma once

// Find free space on a 1-D range (used to place the taskbar mini meter in a gap between buttons).

#include <optional>
#include <vector>

namespace aum::slot {

struct Interval {
    int left = 0;
    int right = 0; // exclusive
};

// occupied: spans that already have content (may overlap, unsorted).
// Usable range [rangeLeft, rangeRight). Returns the left coordinate of the slot (`width` wide, `margin` from content).
// Prefers the gap at the right edge (by the system tray); else the rightmost gap that fits. Always right-aligned.
// stickTo: only consider the gap that contains this coordinate (keeps the meter from jumping between gaps).
std::optional<int> findSlot(std::vector<Interval> occupied, int rangeLeft, int rangeRight, int width, int margin,
                            std::optional<int> stickTo = std::nullopt);

} // namespace aum::slot
