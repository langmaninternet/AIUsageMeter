#pragma once

#include "model/types.h"
#include "providers/provider.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace aum {

struct PollPolicy {
    std::chrono::seconds active{60}; // a CLI is running
    std::chrono::seconds idle{300};  // no CLI running
};

// Calls fetch() on every provider and merges the results into a UsageSnapshot.
// refresh() is synchronous; start() runs the poll loop on a background thread and calls back with each snapshot.
class UsageService {
public:
    using Callback = std::function<void(const UsageSnapshot&)>;

    UsageService(Platform& platform, std::vector<std::unique_ptr<IProvider>> providers, PollPolicy policy = {});
    ~UsageService();

    UsageSnapshot refresh(const FetchContext& ctx = {});

    void start(Callback cb);
    void stop();
    void requestRefresh(bool forceLive = true); // poll now (user pressed Refresh, woke from sleep…)

    const std::vector<std::unique_ptr<IProvider>>& providers() const { return m_providers; }

private:
    Platform& m_platform;
    std::vector<std::unique_ptr<IProvider>> m_providers;
    PollPolicy m_policy;
    std::mutex m_fetchMutex; // providers are not thread-safe: one fetch at a time

    std::mutex m_mutex;
    std::condition_variable_any m_cv;
    bool m_wake = false;
    std::atomic<bool> m_forceLive{false};
    std::jthread m_thread;
};

} // namespace aum
