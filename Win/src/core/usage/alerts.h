#pragma once

// Notification rules (docs/05-ui-widget.md#notifications): each window alerts once at 80% and once at 95%,
// and alerts when the window resets. Pure logic; the UI only displays.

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
    int threshold = 0;        // Kind::Threshold: 80 or 95
    double usedPercent = 0;   // current value
};

class AlertTracker {
public:
    explicit AlertTracker(std::vector<int> thresholds = {80, 95}) : m_thresholds(std::move(thresholds)) {}

    // First time a window is seen: record its state only, no alert (avoids a burst of alerts on app start).
    std::vector<Alert> update(const UsageSnapshot& snap);

private:
    struct State {
        std::optional<SysSeconds> resetsAt;
        double percent = 0;
        unsigned fired = 0; // bit i = m_thresholds[i] already alerted
    };
    std::vector<int> m_thresholds;
    std::map<std::string, State> m_states;

    unsigned firedFor(double percent) const;
};

} // namespace aum
