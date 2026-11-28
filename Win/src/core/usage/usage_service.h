#pragma once

#include "model/types.h"
#include "providers/provider.h"

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace aum {

struct PollPolicy {
    std::chrono::seconds active{60};  // có CLI đang chạy
    std::chrono::seconds idle{300};   // không có CLI nào chạy
};

// Gọi fetch() trên tất cả provider, gộp kết quả thành UsageSnapshot.
// refresh() chạy đồng bộ; start() chạy vòng poll trên luồng nền và gọi callback mỗi lần có snapshot mới.
class UsageService {
public:
    using Callback = std::function<void(const UsageSnapshot&)>;

    UsageService(Platform& platform, std::vector<std::unique_ptr<IProvider>> providers, PollPolicy policy = {});
    ~UsageService();

    UsageSnapshot refresh(const FetchContext& ctx = {});

    void start(Callback cb);
    void stop();
    void requestRefresh(); // poll ngay (ví dụ người dùng bấm Refresh, file watcher báo thay đổi)

    const std::vector<std::unique_ptr<IProvider>>& providers() const { return m_providers; }

private:
    Platform& m_platform;
    std::vector<std::unique_ptr<IProvider>> m_providers;
    PollPolicy m_policy;
    std::mutex m_fetchMutex; // provider không thread-safe: chỉ một fetch tại một thời điểm

    std::mutex m_mutex;
    std::condition_variable_any m_cv;
    bool m_wake = false;
    std::jthread m_thread;
};

} // namespace aum
