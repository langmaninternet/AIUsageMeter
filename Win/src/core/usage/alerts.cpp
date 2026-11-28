#include "usage/alerts.h"

namespace aum {

namespace {
constexpr auto kResetTolerance = std::chrono::minutes(2); // resets_at jitters by a few seconds between reads
}

unsigned AlertTracker::firedFor(double percent) const {
    unsigned bits = 0;
    for (std::size_t i = 0; i < m_thresholds.size(); ++i) {
        if (percent >= m_thresholds[i]) {
            bits |= 1u << i;
        }
    }
    return bits;
}

std::vector<Alert> AlertTracker::update(const UsageSnapshot& snap) {
    std::vector<Alert> out;
    for (const auto& p : snap.providers) {
        for (const auto& w : p.windows) {
            if (!w.usedPercent || w.confidence == Confidence::Unknown) {
                continue;
            }
            const double pct = *w.usedPercent;
            const std::string key = std::string(toString(p.id)) + "/" + toString(w.kind) + "/" + w.label;
            auto it = m_states.find(key);
            if (it == m_states.end()) {
                m_states[key] = State{w.resetsAt, pct, firedFor(pct)};
                continue;
            }
            State& st = it->second;
            bool reset = false;
            if (st.resetsAt && pct < st.percent) {
                // New window: resetsAt moved later, or resetsAt disappeared (Codex: the old window expired).
                reset = !w.resetsAt || *w.resetsAt > *st.resetsAt + kResetTolerance;
            }
            if (reset) {
                if (st.percent > 0) {
                    out.push_back(Alert{Alert::Kind::Reset, p.id, w.label, 0, pct});
                }
                st.fired = firedFor(pct); // thresholds already crossed in the new window are not re-alerted
            }
            for (std::size_t i = 0; i < m_thresholds.size(); ++i) {
                unsigned bit = 1u << i;
                if (pct >= m_thresholds[i] && !(st.fired & bit)) {
                    st.fired |= bit;
                    // If several thresholds are crossed at once, alert only the highest.
                    if (!out.empty() && out.back().kind == Alert::Kind::Threshold && out.back().provider == p.id &&
                        out.back().windowLabel == w.label) {
                        out.back().threshold = m_thresholds[i];
                    } else {
                        out.push_back(Alert{Alert::Kind::Threshold, p.id, w.label, m_thresholds[i], pct});
                    }
                }
            }
            st.percent = pct;
            st.resetsAt = w.resetsAt;
        }
    }
    return out;
}

} // namespace aum
