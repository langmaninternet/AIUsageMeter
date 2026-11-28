#pragma once

// Tìm chỗ trống trên một dải 1 chiều (dùng để đặt taskbar mini meter vào khoảng trống giữa các nút).

#include <optional>
#include <vector>

namespace aum::slot {

struct Interval {
    int left = 0;
    int right = 0; // không bao gồm
};

// occupied: các vùng đã có nội dung (có thể chồng nhau, chưa sắp xếp).
// Dải khả dụng [rangeLeft, rangeRight). Trả về tọa độ trái của chỗ đặt (rộng `width`, cách nội dung `margin`).
// Ưu tiên khe sát mép phải (cạnh khay hệ thống, căn phải); không đủ thì khe đủ rộng gần mép phải nhất (căn trái).
std::optional<int> findSlot(std::vector<Interval> occupied, int rangeLeft, int rangeRight, int width, int margin);

} // namespace aum::slot
