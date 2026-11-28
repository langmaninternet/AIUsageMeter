#pragma once

// Pace of requests to a provider's usage endpoint (approach borrowed from JProject):
// every 5 minutes after a good answer or when there is no token to ask with;
// after a failure (network, 401, 429, 5xx) wait 5, 10, 20, 40, then 60 minutes.

#include <chrono>

namespace aum {

class LiveGate {
public:
    static constexpr std::chrono::seconds kInterval{300};
    static constexpr std::chrono::seconds kMaxWait{3600};

    bool due(std::chrono::sys_seconds now) const { return now >= m_nextAt; }

    // status: 200 = success, 0 = no token / not asked, anything else (incl. -1 network) = failure.
    void done(std::chrono::sys_seconds now, int status) {
        if (status == 200 || status == 0) {
            m_failures = 0;
            m_nextAt = now + kInterval;
            return;
        }
        m_failures = m_failures < 10 ? m_failures + 1 : 10;
        auto wait = kInterval * (1LL << (m_failures - 1));
        m_nextAt = now + (wait < kMaxWait ? wait : kMaxWait);
    }

    // Ask again on the next poll (user pressed Refresh).
    void reset() { m_nextAt = {}; }

    int failures() const { return m_failures; }
    std::chrono::sys_seconds nextAt() const { return m_nextAt; }

private:
    std::chrono::sys_seconds m_nextAt{};
    int m_failures = 0;
};

} // namespace aum
