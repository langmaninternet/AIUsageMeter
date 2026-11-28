#pragma once

// Windows implementation of the core/ platform services.

#include "platform/platform.h"

namespace aum::win {

class WinHttpClient final : public IHttpClient {
public:
    WinHttpClient();
    ~WinHttpClient() override;
    Result<HttpResponse> send(const HttpRequest& request) override;

private:
    void* m_session = nullptr; // HINTERNET
};

// Reads credentials from a file. READ ONLY.
class WinCredentialStore final : public ICredentialStore {
public:
    explicit WinCredentialStore(const IEnvironment& env) : m_env(env) {}
    Result<std::string> read(CredentialId id) override;

private:
    const IEnvironment& m_env;
};

class ToolhelpProcessScanner final : public IProcessScanner {
public:
    std::vector<int> count(std::span<const ProcessQuery> queries) override;
};

class WinEnvironment final : public IEnvironment {
public:
    WinEnvironment();
    std::filesystem::path homeDir() const override { return m_home; }
    std::filesystem::path configDir() const override { return m_config; }
    std::filesystem::path dataDir() const override { return m_data; }
    std::string getEnv(const char* name) const override;

private:
    std::filesystem::path m_home, m_config, m_data;
};

} // namespace aum::win
