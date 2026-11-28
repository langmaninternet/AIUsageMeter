#include "util/slot.h"

#include <algorithm>

namespace aum::slot {

std::optional<int> findSlot(std::vector<Interval> occupied, int rangeLeft, int rangeRight, int width, int margin) {
    if (width <= 0 || rangeRight - rangeLeft < width) {
        return std::nullopt;
    }
    // Cắt vào dải, bỏ vùng rỗng, sắp xếp và gộp.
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
    // Các khe trống, từ phải sang trái.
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
    for (std::size_t i = 0; i < gaps.size(); ++i) {
        const auto& g = gaps[i];
        const bool touchesRight = g.right == rangeRight;
        const bool touchesLeft = g.left == rangeLeft;
        // Mép dải (mép taskbar / mép khay) không cần margin phía đó... trừ phía khay để không dính vào nút ^.
        int need = width + (touchesLeft ? 0 : margin) + margin;
        if (g.right - g.left < need) {
            continue;
        }
        if (i == 0 && touchesRight) {
            return g.right - margin - width; // sát khay, căn phải
        }
        return g.left + (touchesLeft ? 0 : margin); // căn trái, ngay sau nội dung bên trái
    }
    return std::nullopt;
}

} // namespace aum::slot
