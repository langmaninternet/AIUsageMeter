#pragma once

#include "model/types.h"
#include "platform/platform.h"

#include <memory>

namespace aum {

struct ProviderCapabilities {
    bool officialNumbers = false; // có số % chính thức từ provider
    bool canPrime = false;        // prime có dời được giờ reset không
    int sessionWindowMinutes = 0; // độ dài window "5h" (0 = không có)
};

struct Platform {
    IHttpClient& http;
    ICredentialStore& credentials;
    IProcessScanner& processes;
    IEnvironment& env;
    IClock& clock;
};

struct FetchContext {
    bool allowNetwork = true; // false: chỉ dùng nguồn local (ví dụ khi đang bị rate limit)
};

class IProvider {
public:
    virtual ~IProvider() = default;
    virtual ProviderId id() const = 0;
    virtual ProviderCapabilities capabilities() const = 0;
    virtual ProcessQuery processQuery() const = 0;
    // Luôn trả ProviderStatus (kể cả khi lỗi: lastError được điền, windows có thể rỗng). Không ném exception.
    virtual ProviderStatus fetch(const FetchContext& ctx) = 0;
};

std::unique_ptr<IProvider> makeClaudeProvider(Platform& platform);
std::unique_ptr<IProvider> makeCodexProvider(Platform& platform);

} // namespace aum
