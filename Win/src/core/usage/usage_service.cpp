#include "usage/usage_service.h"

namespace aum {

UsageService::UsageService(Platform& platform, std::vector<std::unique_ptr<IProvider>> providers, PollPolicy policy)
    : m_platform(platform), m_providers(std::move(providers)), m_policy(policy) {}

UsageService::~UsageService() {
    stop();
}

UsageSnapshot UsageService::refresh(const FetchContext& ctx) {
    std::lock_guard lock(m_fetchMutex);
    std::vector<ProcessQuery> queries;
    for (const auto& p : m_providers) {
        queries.push_back(p->processQuery());
    }
    auto counts = m_platform.processes.count(queries);

    UsageSnapshot snap;
    snap.takenAt = m_platform.clock.now();
    for (std::size_t i = 0; i < m_providers.size(); ++i) {
        ProviderStatus st;
        try {
            st = m_providers[i]->fetch(ctx);
        } catch (const std::exception& e) {
            // Providers must not throw, but never let it crash the app.
            st.id = m_providers[i]->id();
            st.fetchedAt = snap.takenAt;
            st.lastError = Error{ErrorCode::Internal, e.what()};
        }
        st.runningProcesses = i < counts.size() ? counts[i] : 0;
        snap.providers.push_back(std::move(st));
    }
    return snap;
}

void UsageService::start(Callback cb) {
    stop();
    m_thread = std::jthread([this, cb = std::move(cb)](std::stop_token stop) {
        while (!stop.stop_requested()) {
            FetchContext ctx;
            ctx.forceLive = m_forceLive.exchange(false);
            auto snap = refresh(ctx);
            bool anyRunning = false;
            for (const auto& p : snap.providers) {
                anyRunning |= p.runningProcesses > 0;
            }
            cb(snap);
            std::unique_lock lock(m_mutex);
            m_cv.wait_for(lock, stop, anyRunning ? m_policy.active : m_policy.idle, [this] { return m_wake; });
            m_wake = false;
        }
    });
}

void UsageService::stop() {
    if (m_thread.joinable()) {
        m_thread.request_stop();
        m_cv.notify_all();
        m_thread.join();
    }
}

void UsageService::requestRefresh(bool forceLive) {
    if (forceLive) {
        m_forceLive = true;
    }
    {
        std::lock_guard lock(m_mutex);
        m_wake = true;
    }
    m_cv.notify_all();
}

} // namespace aum
