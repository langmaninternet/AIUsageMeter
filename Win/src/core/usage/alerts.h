#pragma once

// Quy tắc thông báo (docs/05-ui-widget.md#thông-báo): mỗi window báo một lần khi đạt 80% và 95%,
// và báo khi window vừa reset. Logic thuần, UI chỉ hiển thị.

#include "model/types.h"

#include <map>
#include <string>
#include <vector>

namespace aum {

struct Alert {
    enum class Kind { Threshold, Reset };
    Kind kind = Kind::Threshold;
    ProviderId provider = ProviderId::Claude;
    std::string windowLabel;
    int threshold = 0;        // Kind::Threshold: 80 hoặc 95
    double usedPercent = 0;   // giá trị hiện tại
};

class AlertTracker {
public:
    explicit AlertTracker(std::vector<int> thresholds = {80, 95}) : m_thresholds(std::move(thresholds)) {}

    // Lần đầu thấy một window: chỉ ghi nhận trạng thái, không báo (tránh báo dồn khi vừa mở app).
    std::vector<Alert> update(const UsageSnapshot& snap);

private:
    struct State {
        std::optional<SysSeconds> resetsAt;
        double percent = 0;
        unsigned fired = 0; // bit i = đã báo m_thresholds[i]
    };
    std::vector<int> m_thresholds;
    std::map<std::string, State> m_states;

    unsigned firedFor(double percent) const;
};

} // namespace aum
