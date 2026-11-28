#pragma once

#include "model/types.h"
#include "platform/platform.h"

#include <memory>

namespace aum {

struct ProviderCapabilities {
    bool officialNumbers = false; // the provider gives official percentages
    bool canPrime = false;        // can priming move the reset time
    int sessionWindowMinutes = 0; // length of the "5h" window (0 = none)
};

struct Platform {
    IHttpClient& http;
    ICredentialStore& credentials;
    IProcessScanner& processes;
    IEnvironment& env;
    IClock& clock;
};

struct FetchContext {
    bool allowNetwork = true; // false: local sources only
    bool forceLive = false;   // user asked to refresh: ask the endpoint now (still at most once a minute)
};

class IProvider {
public:
    virtual ~IProvider() = default;
    virtual ProviderId id() const = 0;
    virtual ProviderCapabilities capabilities() const = 0;
    virtual ProcessQuery processQuery() const = 0;
    // Always returns a ProviderStatus (on failure lastError is set and windows may be empty). Never throws.
    virtual ProviderStatus fetch(const FetchContext& ctx) = 0;
};

std::unique_ptr<IProvider> makeClaudeProvider(Platform& platform);
std::unique_ptr<IProvider> makeCodexProvider(Platform& platform);

} // namespace aum
